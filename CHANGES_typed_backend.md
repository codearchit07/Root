# Typed-register backend (G_patched_17): the new VM is now the only pipeline

The old pipeline (Value registers, generic opcodes, AOT, JIT, threads) moved to old/ (see old/README.txt). `gsc` always runs mono + typer + sema + TirGen; `gsvm` runs the typed bytecode.

| Command | Effect |
|---|---|
| `gsc f.gs -o f.gsrc` / `gsvm f.gsrc` | compile / run typed bytecode |
| `gsc --run f.gs` | compile and run in-process |
| `gsc --disassemble f.gs` | also write a typed-bytecode listing |
| `GS_TYPER_STATS=1`, `GS_TYPER_VERBOSE=1` | typer coverage / unresolved expressions |

## New files (src/)
`gs_typeref.h` canonical type strings | `gs_ast_clone.h` AST deep clone with type rewrite | `gs_mono.h`, `gs_mono_reg.h`, `gs_import_src.h` monomorphization |
`gs_typer.h` typer | `gs_vmregs.h` register banks (`VMRegisterInfo`, `VMRegisters`) | `gs_typed_exec.h` typed arithmetic on banks |
`gs_tir.h` typed IR | `gs_tirgen.h` generator (per-bank stack register allocation) | `gs_tvm.h` interpreter (per-bank register windows, frame Value slots) |
`gs_strobj.h` GC-managed string object. Arrays reuse `ArrayObj`/`GSArray` from `gs_types.h` / `gs_gsarray.h` (elements are Values; opcodes NewArr_/LdElem_/StElem_ per element kind).

## Modified files
`gs_tops.h` typed opcodes (own enum `TOp`), `gs_tbytecode.h` .gsrc format + disassembler | `gs_ast.h` (Expr::sty/ty, CallExpr::target) | `gs_parser.{h,cpp}` (nested generic type args kept: parseTypeCanon) | `gs_sema.h` (records Expr::sty, nested type args known) |
`gsc_main.cpp`, `gsvm_main.cpp` (rewritten drivers) | `Makefile`, `CMakeLists.txt` (typed pipeline only).

## Register model
Typed banks i8,u8,i32,u32,i64,u64,f32,f64 (bool -> u8, i16 -> i32, u16/char -> u32). A reference register lives in the u64 bank and points at a
`Value` in the frame's slot array (or the string pool). Registers are never Values and the GC never scans registers: it scans the live frames'
slots and the pool. Every opcode names its bank (Add_i32, Lt_f64 -> u8, Conv_f64_i16 ...). Per-function register counts come from the compiler.
Strings are `StrObj` objects owned by the existing mark/sweep GC (reference counting is planned as a later replacement).

## Error handling
The typed backend has no try/catch/throw; runtime faults (divide by zero, bad index) stop the program with a message.

## Tests
`tests/typed/run.sh` (7/7 pass: Fib, Numeric, Strings, NarrowTypes, Arrays, ArrayGc, ArrayTrap): compile + run + compare with `.expected`. `tests/regression/run.sh`: language-semantics suite, 47 of 80 pass (the rest need arrays, objects, lambdas, nullables, statics, natives).

## Not done yet in the typed backend
Objects/fields/virtual calls, lambdas, nullable types, static fields, mut-ref parameters, string methods, spilling beyond 256 registers per bank, immediates and fused compare-branch,
serialization of typed bytecode, a typer that reports mismatches as errors.

## G_patched_18: objects
- Classes and structs: instance fields (typed LdFld_/StFld_ per kind, TLdFldRef/TStFldRef), constructors (base ctor, then field initializers, then body; overload by arity/types; synthesized default ctor), `this`, inheritance, virtual calls through per-class vtables (TCallV, slots shared with the base), `base.M()` direct call, null tests and reference equality (TIsNull/TRefEq/TRefNe), nullable class types `T?`.
- Structs are value types: copy on assign/pass/return (TClone, deep over inline struct fields), default construction `My m;`, struct literals `P{..}`.
- Not yet: interfaces, static fields/static init, properties, enums, extension methods, arrays of struct (elements start null), default/named args.

## G_patched_19: static fields and static init
- Static fields live in VM globals (typed LdSFld_/StSFld_ per kind, TLdSFldRef/TStSFldRef; the GC marks them). Each class with static fields or static blocks gets a `.cctor` (field initializers and static blocks in declaration order).
- Class init is lazy, once, base class first (TInitCls, per-class state; circular use sees values assigned so far). Triggers: static field access, static call, `new`, entry class before Main; code inside the class itself (or a subclass) skips the check. .gsrc format v3.
- Static classes are now registered as classes too. Not yet: static fields of struct type, failing initializers (needs exceptions).

## G_patched_20: interfaces
- Interface-typed values are references (params, locals, fields, arrays, returns, null). Calls through an interface use TCallI: every interface method gets a signature key id (name + parameter types); each class has a table key -> function built from its resolved vtable, so inherited implementations and overrides dispatch correctly. Base interfaces are searched for the method. .gsrc format v4.
- Language notes found: implementing an interface method needs `override`; sema rejects an `IDerived -> IBase` interface upcast; `main` is a reserved word; same-arity overloads are not allowed.

## G_patched_21: properties and enums
- Properties: `get`/`set` bodies, auto-properties (`{ get; set; }`, private set, initializers), static properties, abstract/virtual/override properties. Each accessor is a synthetic method `get_X`/`set_X` (instance ones share the vtable machinery; static ones are plain calls); auto-properties get a hidden backing field (`$bf_X`, instance or static). Reads, writes, `+=`, `++` all go through the accessors.
- Enums are i32 in the typed backend: the Typer maps every enum type name to i32 (canonPrim), `Color.Green` is a constant (implicit values continue from the previous one), enum arrays/fields/params/returns/compare/casts work.
- Not done: extension methods. The parser only stores them; sema rejects calls on classes and primitives, rejects `this` in their bodies, and `Param::isThisParam` is never set or used by any stage, so the receiver convention is undefined. The old VM also marked them unsupported. This needs a language decision first.
- Still open: arrays of struct (elements start null), default/named arguments, Println of an enum prints its integer.

## G_patched_22: function-based language pieces, print, system, mut &T
- Call vs invoke: `TCall` = function call (top-level / static functions, static accessors); `TInvoke` (direct, constructors, base.M()), `TInvokeV` (virtual), `TInvokeI` (interface) = object/class method calls.
- Top-level functions are allowed (`fn name(p: T) -> R { }`) and `main() { }` is the entry (class-based `static Main` still works). Parser change: top-level `fn`/`main` no longer rejected.
- `print(objects..., file: system.stdout, sep: " ", end: "\n", flush: false)` is the only output function (builtin, no import). `Print`, `Println` and the `Console` class (module/System/Console.gs, examples/ConsoleExample.gs) are removed; all .gs sources in tests, examples, libs_demos and modules were converted mechanically (Print(x) -> print(x, end: "")). VM: TSetOut / TPrintSp / TFlush (file: redirects the print ops).
- `system` package: system.stdin / stdout / stderr are values of type Stream (an i32 file descriptor 0/1/2); sema, typer and TirGen know the `system` namespace.
- `mut &T` parameters are true references: the parameter register holds a pointer to the caller's storage cell and the call op passes the pointer (TFunc::paramByRef) instead of copying. The caller passes the address of a field (TFldAddr), static (TSFldAddr), array element (TElemAddr) or the cell of a reference-typed local; a primitive local that lives in a typed register is lent a temporary cell for the duration of the call (StRef before, LdRef after; one shared cell if the same variable is passed twice). The callee reads/writes primitives through LdRef_/StRef_; reference-typed mut parameters need nothing special (their register already points at the caller's cell). Not supported: mut & in constructors and interface methods (compile error).
- Not done yet: lambdas / function values, `ref` locals (removed from the language by decision, the RefLocals regression test no longer applies), default and variadic parameters for user functions (only print has them, as a builtin), mut & through interface calls/constructors.

## G_patched_23: fn syntax, true mut & references, lambdas
- Syntax (parser, GS0004): every function, method and interface member is declared `[modifiers] fn name(params) -> type { }` (no arrow = void); the entry is `fn main()` (a bare `main()` is an error); constructors, properties, fields and delegates are unchanged. All .gs sources (tests, examples, libs_demos, modules; 228 files) were converted.
- `mut &T` is a true reference (see G_patched_22 notes, now implemented with pointers): TFunc::paramByRef, LdRef_/StRef_, TFldAddr/TSFldAddr/TElemAddr; no copy-in/copy-out.
- Lambdas and delegates: `delegate R Name(params);` types are references to closure objects (InstObj with cls = -1, fn = function index, captured values in f); `(a, b) => expr` and block bodies; parameter types come from the delegate signature (Typer: dsig_, lamExpect_); captured locals are copied by value when the lambda is created (as in the old VM), `this` is captured as a reference; closures can be passed, returned, stored in fields, nested; calls through a delegate variable use TInvokeC. Lambdas are compiled in two passes (find captures, then emit); prog_.funcs is a deque. Not supported: using a function name as a delegate value, ref/mut & captures.
- Sema fix: a function whose return type is a delegate was mistaken for a delegate variable (calls typed as the delegate's return type).
- Remaining regression failures (21): string builtins and string methods (AnsiColors, EscapesOk, StringBuiltins, CharPrint), collections from the module library (Collections, Literals, LetInference), natives (FileIo, HttpGet, SocketClient/Server, JsonRoundTrip, SerializerRoundTrip, LibsUrlBase64Strings), cstring, sizeof, null-safety forms, try/catch (StaticInitThrows, MutRefSemantics), ref locals (RefLocals, BorrowTracking: dropped by decision).

## G_patched_24: string methods and builtins
- One op, TStrM (t = StrM id, args[0] = receiver), runs the string methods with the old VM's byte-string semantics and error messages: Trim/TrimStart/TrimEnd, ToUpper/ToLower/Reverse/Capitalize, IsBlank/IsEmpty, Contains/StartsWith/EndsWith/Equals/EqualsIgnoreCase, CharAt, Substring (1 or 2 args)/substringRange, IndexOf (1 or 2 args)/LastIndexOf/Count/CompareTo, Repeat, PadLeft/PadRight (1 or 2 args), Replace/ReplaceFirst/Insert/Remove (1 or 2 args), Split (String[]), ToChars (char[]), ToInt/ToLong/ToFloat/ToDouble/ToBool. Arguments that are String accept a char (converted). Typer's string method table extended (return types).
- Builtin `str(x)` (string form of any value; `$"..{x}.."` interpolation desugars to it) and the `in` operator for `char/String in String`.
- tests/typed: new Strings (all methods, GC loop, bounds trap); the original Strings test is now StringsBasic.
- Regression: 63/80. Remaining: library collections (Collections, Literals, LetInference), natives (FileIo, HttpGet, SocketClient/Server, JsonRoundTrip, SerializerRoundTrip, LibsUrlBase64Strings), CStringBytes, SizeofTest, NullSafety, try/catch (StaticInitThrows, MutRefSemantics), ref locals (RefLocals, BorrowTracking: dropped).

## G_patched_25: no null / nullable, new examples
- The language has no `null` and no nullable types: the parser rejects `null` and `T?` (GS0005, "use Optional<T>"); ternaries are unaffected. `nullptr` remains for raw pointers. `new String[n]` now starts with empty strings (TNewArrStr); object arrays start unset and reading an unset element is a runtime error ("unset reference"). Removed the obsolete tests NullSafety, errors/LetNull, errors/NullAccess; rewrote the typed tests that used null (Objects, ObjGc, Props, Interfaces; ObjNull became ObjRefs).
- Modules rewritten without null: threading (Coroutine/Task/WhenState/Coroutines use `has...` flags, `instanceof` + cast instead of `as`), Strings (IsNullOrEmpty/IsNullOrBlank removed), Object.EqualsStatic, Json. All modules compile (`import <pkg>;`).
- Examples: 91 files replaced by 16 short ones (01_basics .. 16_perf, plus NativeExample, the helpers/, imported_fields_demo/ and AutoImport/ fixtures), all `fn main()`, `print`, no null. `examples/check.sh` compiles them and says which run on the typed VM (07_lambdas, 08_borrowing), which only pass the front end, and what the typed backend still lacks.
- Compiler usage note: library modules are searched in ./module and project packages in the current directory; from another directory pass `--module-dir <GS>/module --project-root <dir>`.
- Facts found while reading the old examples (all part of the language, still to port to the typed backend): default and named arguments for user functions, try/catch/finally/throw, Tuple, HashMap, Pair, Optional, destructors `~T()`, operator overloading, `cast<T>(x)` and runtime-checked `(T)x` downcasts, `use Class::*`, `Class::member`, `@inline`, object literals `new T{...}`, nested classes, `System.load` native plugins and the C++ binding API.

## Typed tuples (31)
- `(int, String) t = (1, "a");`, 2 to 4 elements, nested; also as parameter and return types.
- `t[0]` needs a constant index; `t.Item0` and `t.Size()` work. Tuples are immutable.
- A literal takes its types from the declaration or return type; otherwise all elements must be literals.
- The old Object-based `Tuple` class is removed.

## Inference and destructuring (32)
- Tuple literals take element types from variables and expressions: `let u = (a, 2);`, `xs.Add((i, i * i));`.
- Tuple types work as type arguments (`List<(int, int)>`) and as for-each variables.
- Destructuring: `let (a, b) = t;`, `(a, b) = (b, a);`, `_` skips an element.
- Generic functions and static methods infer type arguments: `identity(7)`.
- Not supported: `t[i]` with a runtime index (compile error).

## G_patched_33: compile-time features only (no new opcodes, VM unchanged)
* Generic instance methods: `obj.M<int>(x)`, `this.M(x)`, `M<int>(x)`, with type inference.
* `where T : Base/Interface` on generic classes is checked when the class is instantiated.
* `x in obj` compiles to `obj.Contains(x)`, so any G# class (List, HashSet, your own) supports `in`.

## G_patched_34: compile-time evaluation (src/gs_consteval.h; VM unchanged)
* `constexpr fn`, `constexpr [type] name = expr;` (top level or local), `static_assert(cond, "msg")`.
* `if constexpr (cond)`: only the taken branch is kept and type checked.
* Traits: `is_same<A,B>()`, `is_integral<T>()`, `is_floating<T>()`, `is_class<T>()`, `is_base_of<B,D>()`, `has_method<T>("name")`.
* Compile-time values are int, double, bool, char and String. Not yet: long/unsigned, arrays or objects, static methods, class-level constexpr.

## G_patched_35
* `error Name { A(T), B }` declarations; `Result.Ok(x)`, `Result.Err(e)`, `Enum.Variant` without parentheses.
* `lang/Arrays.gs` is now generic (`Arrays.Sort`, `Sum`, `Format`, ...); the `...Ints/...Doubles/...Strings` names are gone.
  `MathUtil.ClampInt` is gone: use the generic `MathUtil.Clamp`, `Min`, `Max`.
* New modules: `PriorityQueue<T>`, `Deque<T>`, `Ascii`, `Debug.Assert` (removed by `-DNDEBUG`).
* Fixed: generic inference for `mut &T[]` arguments; library generic static methods can be instantiated.

## G_patched_36: prelude (module/prelude, src/gs_prelude.h)
* Tuple2..4 are ordinary G# generics in prelude/Tuple.gs (no more source built inside the parser).
* Math.Min/Max/Abs/Sign/Clamp/ToRadians/ToDegrees/PI/E are G# in prelude/Math.gs; seven VM natives removed.
  Behaviour change: with int arguments Min/Max/Abs/Clamp now return int (so `Math.Max(7,2)/2` is 3), and Sign returns int.
* `x in array` stays in the code generator: a G# version would need types that are only known after inference.

## G_patched_37: variadic generics (src/gs_variadic.h, token expansion before parsing)
* `class C<T...>`, `fn f<H, T...>(H head, T... rest)`, `args...`, `sizeof...(T)`, `for (x in args)`.
* `Tuple<T...>` is one variadic class in prelude/Tuple.gs; tuples have 2 to 32 elements.
* Limits: a variadic template must be used in the file that declares it; class packs need explicit `<..>`.

## G_patched_38
* Variadic templates work across files; `new C(args)` infers type arguments (any generic class, variadic or not).
* C++ folds: `(args + ...)`, `(... && args)`, `(init + ... + args)`, `(args * ... * init)`; `sizeof(T)` also counts a pack.
* `f<T>(..)` on a class type parameter inside a generic class; `where T : X` on generic functions.
* Limits: a library's own non-generic code cannot call that library's variadic functions; inferred `new C(args)`
  needs every type parameter to appear in the constructor, and is used with `let` or an explicit `C<..>` type.

## G_patched_39
* A module's own code that uses its variadic templates is compiled with the program.
* `new C(..)` takes missing type arguments from the declared, return or parameter type.
* `fn init(..)` constructors. `extension T { fn m() }` works (lowered to functions, gs_lower.h); it may modify `this`.
* `new C[n]` builds every element when C has a constructor without required arguments (prelude/Array.gs).
  ObjRefs.expected changed accordingly. Other classes still trap on an unset element.
* `constexpr` class fields and static methods; compile-time `uint`, `long`, `ulong` (int arithmetic still wraps at 32 bits).

## G_patched_40: native calls (docs/native_plugins.md)
* `native fn`, `System.load` -> Result, `reg.add<&fn>("Class.method")`, one opcode TCallNative; .gsrc version 6 (recompile old files).
* Arguments are views of VM memory (no copy in or out). examples/NativeExample.* (AOT era) moved to old/examples.
