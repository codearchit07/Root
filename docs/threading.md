# Threading in G#

Task-based concurrency: `async`/`await` with `Task<T>`, CPU work on a native thread pool, cancellation tokens, and
frame-based coroutines (`IEnumerator` / `yield`) for engine scripts.

```gs
import System;
import threading;

public class Example {
    public static async Task<int> CalculateAsync() {
        int result = await Task.Run(() => { return HeavyCalculation(); });
        return result;
    }
    public static IEnumerator OpenDoor() {
        PlayDoorAnimation();
        yield return new WaitForSeconds(2.0);
        UnlockDoor();
    }
}
```

Status: **the VM implements all of it.** The AOT backend does not support `async`/`await`/`yield` yet and says so with a
clear error (see [AOT status](#aot-status)). Runnable examples are in `threads/`; run them with `threads/run.sh`.

## The execution model: isolates, not shared memory

Every OS thread that runs G# code is an **isolate**: a private `RegInterp` with its own heap, its own GC, its own static
fields. Nothing is shared between isolates, so there is **no global lock and no data race on G# objects**.

* `Task.Run(f)` hands `f` to a bounded native pool (`src/gs_task_rt.h`, `GS_THREADS` or hardware threads - 1, 2..16
  workers, started on first use). The closure runs in the worker's isolate. What it captures crosses the boundary like
  this: **numbers, bools and strings are copied; objects, arrays and dictionaries are shared** (next section). The
  return value comes back the same way.
* A worker isolate is created once per pool thread and reused, so `static` fields are **per worker** (like
  thread-locals) and survive between the tasks that thread runs.
* What cannot cross: native-engine objects (anything wrapping a C++ pointer), raw pointers, and iterator/coroutine
  frames. Capturing one in a `Task.Run` lambda fails with a clear exception. Exceptions thrown by a task are copied.
* Everything that resumes G# code runs on the isolate's **own thread**, from its run loop: `await` continuations, timer
  callbacks, `Task` completion. A worker never writes into a Task owned by another thread; it posts its result to the
  owner's inbox. So `Task` itself needs no locks, and **an `await` always resumes on the thread that started it**
  (on the main thread for script code -- there is no accidental parallelism inside a script).
* The process allocator is shared (blocks are freed by a different thread than allocated them: jobs, packets). It is
  protected by a spin lock that is switched on only when the first worker thread starts; single-threaded programs
  never take it.

## Shared data and `lock`

```gs
public class SharedData { public int Counter = 0; }

SharedData data = new SharedData();
Task a = Task.Run(() => { lock (data) { data.Counter++; } });
Task b = Task.Run(() => { lock (data) { data.Counter++; } });
await Task.WhenAll(a, b);
Console.WriteLine(data.Counter);     // 2
```

An object (class instance), array or dictionary that is captured by a `Task.Run` lambda, returned from one, or locked,
becomes **shared**: every thread that can reach it sees the same object. `lock (x) { ... }` gives one thread at a time
the right to run the block for that `x`; it is re-entrant, nests (`lock (a) { lock (b) { ... } }`), and releases `x` when
the block ends -- by falling out, `return`, `break`, or an exception. `lock` blocks only the calling thread; the other
isolates keep running. `await` and `yield` are not allowed inside a lock (GS0308): the lock would stay held while the
thread does other work. Locking a null throws `NullReferenceException`; locking a number or string is an error.

How it works (and why it stays fast): each isolate keeps an ordinary local **replica** of every shared object, so field
and element access run at normal speed with no per-access locking. The authoritative copy lives in a process-wide cell,
and replicas are synchronised at defined points -- the Java memory model's release/acquire:

| Point | What happens |
|---|---|
| `lock (x)` enters | acquire: take the monitor, then update every local replica from the latest published state |
| `lock (x)` exits | release: publish what this thread changed in `x` and everything reachable from it, then drop the monitor |
| `Task.Run(f)` | the graph `f` captures is published before the worker starts |
| a task ends | the worker publishes everything it touched; the awaiting thread updates its replicas before resuming |

Changes are published as a per-field merge against the version the replica last saw, so two threads writing different
fields of one object never overwrite each other. **Code that follows the rules -- guard shared data with `lock`, or hand
it over through a task -- sees sequentially consistent data.** Unsynchronised racy access (a read or `x++` outside any
lock while another thread writes) is memory-safe but may read stale values and lose updates; that is what `lock` is for.
`T10_SharedRace` runs the same loop with and without the lock: with it the total is always exact, without it increments are lost.
Use one lock for data that must change together (`T08_SharedCollections` guards an array, a dictionary and a nested
object with `lock (inventory)`), and take several locks in a fixed order to avoid deadlock (`T09_Transfers`).

Costs to know: publishing and updating are proportional to the size of the *locked object's graph* (a lock on a
100,000-element array copies 100,000 elements each time it changes), so prefer many small shared objects over one huge
one. A lock on an object that is never shared with another thread still makes it shared (a one-time registration).
Reference cycles between shared objects are not reclaimed until the process exits. Value-type `struct`s reachable from a
shared object are shared by reference, not copied.

### The run loop

`Native.RunLoop()` runs this isolate's queued work until nothing is left: ready continuations, due timers, results
from workers. `gsvm` calls it automatically after `Main` returns (so un-awaited async methods and timers finish), and
a worker calls it after its job returns (so a task can use `await` inside a worker). A task that can never complete
(e.g. an un-set `TaskCompletionSource`) does not keep the process alive.

An engine instead calls `Native.Pump()` once per frame (runs what is ready, returns the number of items run, never
blocks) and `Coroutines.Tick(dt)`. `MainLoop.RunFrames(fps, maxFrames)` is a small ready-made loop doing exactly that.

## `async` / `await`

* `async` goes on a method: `public static async Task<int> F()`, `async Task G()` (no result). It must return `Task`
  or `Task<T>` (GS0301); `return v;` is checked against that (GS0302). `await` is only allowed inside an async
  method (GS0303).
* Calling an async method runs it **synchronously up to its first `await` of an unfinished task**, then returns its
  `Task`. The rest runs later from the run loop. Awaiting an already finished task does not suspend.
* An async method is a **resumable frame**: its registers (locals and temporaries) are kept on the heap while it is
  suspended, then execution continues at the same instruction. This works with loops and `try`/`catch`/`finally`
  around an `await`, and `await` may appear anywhere in an expression.
* `await` re-throws the awaited task's exception at the `await`, where an ordinary `try`/`catch` handles it. A throw
  that escapes an async method is stored in its `Task` (`IsFaulted`, `Error`).
* `await` never blocks a thread. There is deliberately no blocking `Wait()`: `task.Result` on an unfinished task throws
  `TaskNotCompletedException` instead of freezing the thread that must run the continuation.

### `Task<T>` (package `threading`)

| Member | Meaning |
|---|---|
| `Task.Run(f)`, `Task.Run(f, token)` | run `f` on a pool worker; with a token already canceled the task is born canceled |
| `Task.Delay(ms)`, `Task.Delay(ms, token)` | finishes after `ms`, without blocking a thread; canceled early by the token |
| `Task.FromResult(v)` | a finished task |
| `Task.WhenAll(tasks)`, `WhenAll(a, b)`, `(a, b, c)`, `(a, b, c, d)` | finishes when all have; fails with the first failure in order |
| `Task.WhenAny(tasks)` | finishes with the first to finish (its `Result` is that task) |
| `IsCompleted`, `IsCompletedSuccessfully`, `IsFaulted`, `IsCanceled`, `Error` | state |
| `Result` / `GetResult()` | value of a finished task, or throws its exception |
| `OnCompleted(job)` | queue `job` on this isolate's loop when finished |
| `TaskCompletionSource<T>` | a task you finish by hand: `SetResult`, `SetException`, `SetCanceled` |

`Task` with no type argument is the same class used for "no result".

## Cancellation

A `CancellationToken` **requests** cancellation; it never stops a thread. Work has to cooperate:

```gs
public async Task LoadAssetsAsync(CancellationToken token) {
    token.ThrowIfCancellationRequested();
    await Task.Delay(30, token);          // ends as canceled the moment the token is canceled
    token.ThrowIfCancellationRequested();
}
```

* `CancellationTokenSource`: `Token`, `Cancel()`, `CancelAfter(ms)`, `IsCancellationRequested`.
* A token is just the id of a process-wide atomic flag, so the **copy sent to a worker sees `Cancel()` made anywhere**;
  a worker loop polls `token.IsCancellationRequested` / `ThrowIfCancellationRequested()` (see `T04_Cancellation`).
* `OperationCanceledException` thrown in a task (or by an awaited operation) makes that task **canceled**
  (`IsCanceled`), not faulted. `TaskCanceledException` derives from it.
* `token.Register(job)` callbacks run on the isolate that calls `Cancel()`. `Task.Delay(ms, token)` registers one, so
  cancel it from the isolate that is awaiting the delay (normally the main thread).

## Frame coroutines (`IEnumerator`, `yield`)

A method containing `yield` must return `IEnumerator` (GS0305). It is an iterator frame: nothing runs until it is
resumed, and it runs on the **calling thread** -- no OS thread is involved. `Coroutines.Start(routine)` registers it,
and the engine calls `Coroutines.Tick(dt)` once per frame.

| `yield return ...` | waits |
|---|---|
| `null` / `new WaitForNextFrame()` | one frame |
| `new WaitForSeconds(s)` | `s` seconds of the `dt` you pass to `Tick` |
| `new WaitUntil(() => cond)` / `new WaitWhile(...)` | until the condition is true / false (checked each frame) |
| another `IEnumerator` | runs it to completion first (nested coroutine) |
| a `Coroutine` (from `Start`) | until that coroutine finishes |

`return` inside an iterator is rejected (GS0306); use `yield break;`. `Coroutines.Stop(c)`, `StopAll()`, `Count`.

### `yield` is not `await`

They are deliberately different. `yield` waits for **engine scheduling conditions** and is resumed by `Tick()`;
`await` waits for an **asynchronous operation** and is resumed by the run loop. Yielding a `Task` is a runtime error
that says to use `await` in an async method. `T06_Engine` shows both in one frame loop.

## What this design avoids

* **One OS thread per task** -- tasks run on a fixed, bounded pool; `Task.Run` fails cleanly if the queue is full.
* **Blocking `await`** -- there is none; the continuation is queued back to the thread that awaited.
* **Every script in parallel** -- scripts live on the main isolate; only `Task.Run` bodies leave it. Native engine objects
  (scene, physics, UI) cannot be captured by a task at all, and G# objects are only shared through the rules above.
* **`async` without an execution model** -- the runtime contract (below) was defined first.
* **`yield` meaning `await`** -- separate keywords, separate schedulers.

## Runtime contract (what a backend must provide)

`src/gs_task_rt.h` is plain C++17 and knows no G# types:

| Piece | Role |
|---|---|
| `gsrt::ThreadPool` | bounded workers + bounded FIFO; `trySubmit` returns false (never blocks) when full or shut down; `shutdown()` drains and joins |
| `gsrt::Inbox` | thread-safe queue of jobs addressed to one isolate, `outstanding` counter of results still owed |
| `gsrt::flags()` | process-wide atomic booleans behind `CancellationToken` |

On top of it, `module/threading/*.gs` (ordinary G#: `Task`, `CancellationToken`, `Coroutines`, ...) needs only the
primitives of `threading.Native`: `Post`, `PostDelayed`/`CancelTimer`, `RunOnWorker`, `Pump`, `RunLoop`,
`NewFlag`/`SetFlag`/`GetFlag`, `NowMs`, `Sleep`, `ThreadId`, `IsWorker`, `WorkerCount`, and `IEnumerator.MoveNext/GetCurrent`.
The VM implements them in `src/gs_vm_threads.inc`; `Task` and friends are therefore identical in every backend.

The shared-object protocol (cells, replicas, publish/merge) is VM-side in `src/gs_vm_threads.inc` and part of the contract: a backend
must provide `lock` enter/exit with the acquire/release behaviour in the table above.

VM implementation notes: an async/iterator method is flagged `Async`/`Generator` in the method table; calling it builds
a heap frame (`CoroObj`: registers, pc, task) instead of running. `Await` on a pending task registers a continuation
closure (`$fn == "$resume"`) and returns from the interpreter loop; the instruction re-runs when the frame resumes.
`Yield` stores the value and returns. Values handed to a task travel as `Packet`s (flat node tables, cycle-safe): primitives and
strings by value, shared objects as references to their cell.

## AOT status

`gsc --emit-cpp` rejects `await`, `yield` and `lock` with an explicit message, and the `threading.Native` primitives do not
exist in the AOT runtime yet. What is already in place for it: the shared pool/inbox/flags, an allocator that is safe
across threads, and the whole library written in G#. What remains is AOT-specific: (1) the `Native` primitives in the
AOT runtime, (2) one GC heap per thread (the AOT collector is a single global heap today) and generated per-lambda
pack/unpack code (AOT closures are opaque C++ lambdas), and (3) lowering async methods and iterators to state machines
(for example C++20 coroutines whose frames are allocated from the GC heap so the conservative scan sees them).

## Known limits

* Shared objects are replicated, not accessed in place: synchronising a very large locked object is expensive (see
  *Shared data and `lock`*), and unlocked concurrent access may see stale values.
* `await` inside a lambda is not supported (lambdas are not async); an async lambda must be a named async method.
* Workers get the standard library natives (`System`, `io`, `json`, ...). Natives registered by a **host program**
  (`binding/`) exist only on the main isolate.
* Cancellation callbacks registered with `Register` run on the isolate that called `Cancel()`; the flag itself is
  visible everywhere.
