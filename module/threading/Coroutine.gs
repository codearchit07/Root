package threading;
import lang;

public delegate bool Condition();

public class Coroutine {
    public IEnumerator routine;
    public Coroutine parent;          // the coroutine waiting on this one (yield return otherCoroutine)
    public IEnumerator[] stack;       // nested iterators: `yield return SubRoutine();` runs it to completion first
    public int depth;
    public double waitLeft;
    public Condition waitCond;
    public bool hasWaitCond;          // waitCond is only meaningful while this is true (the language has no null)
    public bool waitCondValue;
    public bool finished;
    public bool stopped;
    public Coroutine waitingFor;
    public bool hasWaitingFor;
    public bool started;

    public Coroutine(IEnumerator routine) {
        this.routine = routine;
        this.stack = new IEnumerator[4];
        this.stack[0] = routine;
        this.depth = 1;
        this.finished = false;
        this.stopped = false;
        this.waitLeft = 0.0;
        this.hasWaitCond = false;
        this.hasWaitingFor = false;
        this.started = false;
    }

    public bool IsFinished { get { return this.finished; } }

    private fn Push(IEnumerator e) {
        if (this.depth == this.stack.Length) {
            IEnumerator[] bigger = new IEnumerator[this.depth * 2];
            for (int i = 0; i < this.depth; i++) bigger[i] = this.stack[i];
            this.stack = bigger;
        }
        this.stack[this.depth] = e;
        this.depth = this.depth + 1;
    }

    // true while this coroutine still has to wait before it may run again
    private fn Blocked(double dt) -> bool {
        if (this.hasWaitingFor) {
            if (this.waitingFor.finished) { this.hasWaitingFor = false; return false; }
            return true;
        }
        if (this.hasWaitCond) {
            Condition c = this.waitCond;
            bool v = c();
            if (v == this.waitCondValue) { this.hasWaitCond = false; return false; }
            return true;
        }
        if (this.waitLeft > 0.0) {
            this.waitLeft = this.waitLeft - dt;
            if (this.waitLeft > 0.0) return true;
            this.waitLeft = 0.0;
        }
        return false;
    }

    // advance by one frame of `dt` seconds
    public fn Step(double dt) {
        if (this.finished) return;
        if (this.started && this.Blocked(dt)) return;
        this.started = true;
        while (this.depth > 0) {
            IEnumerator top = this.stack[this.depth - 1];
            if (!top.MoveNext()) {
                this.depth = this.depth - 1;
                continue;                                  // the sub-routine finished: resume its parent in this frame
            }
            Object cur = top.Current;
            if (cur instanceof WaitForSeconds) { WaitForSeconds ws = (WaitForSeconds)cur; this.waitLeft = ws.seconds; return; }
            if (cur instanceof WaitUntil) { WaitUntil wu = (WaitUntil)cur; this.waitCond = wu.cond; this.hasWaitCond = true; this.waitCondValue = true; return; }
            if (cur instanceof WaitWhile) { WaitWhile ww = (WaitWhile)cur; this.waitCond = ww.cond; this.hasWaitCond = true; this.waitCondValue = false; return; }
            if (cur instanceof WaitForNextFrame) return;
            if (cur instanceof IEnumerator) { this.Push((IEnumerator)cur); continue; }
            if (cur instanceof Coroutine) { this.waitingFor = (Coroutine)cur; this.hasWaitingFor = true; return; }
            panic("A coroutine yielded something it cannot wait for. 'yield' waits for engine conditions (WaitForSeconds, WaitUntil, WaitWhile, WaitForNextFrame, a coroutine, an IEnumerator); to wait for a Task use 'await' in an async method.");
        }
        this.finished = true;
    }
}
