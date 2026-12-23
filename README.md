# GScript (G#) v12 -- typed-register VM

```
.gs --parse--> AST --monomorphize--> --type--> --semantic / borrow / null checks--> typed IR --> .gsrc --> gsvm
```

* `make` builds `gsc` (compiler) and `gsvm` (VM). `gsc prog.gs -o prog.gsrc && gsvm prog.gsrc`, or `gsc --run prog.gs`.
* Generics are compile-time only: `Box<int>` becomes the ordinary class `Box_int` (library templates such as `List<T>` are instantiated from `module/` source).
* Every expression gets a precise static type; the compiler picks an exact opcode for it (`Add_i32`, `Lt_f64`, `Conv_i32_i64`, ...), so the VM does no run-time type tests.
* Registers are typed banks (`i8 u8 i32 u32 i64 u64 f32 f64`), never `Value`s. A reference register points at a `Value` in the frame's slot array; strings are
  garbage-collected `StrObj`s. The compiler decides how many registers of each bank a function needs and reuses them aggressively.
* No exceptions: runtime faults stop the program with a message.

## Source map (src/)
`gs_lexer.h gs_parser.* gs_ast*.h gs_sema.h gs_borrow_* gs_null_check.*` front end | `gs_typeref.h gs_ast_clone.h gs_mono*.h gs_import_src.h` monomorphization |
`gs_typer.h` typer | `gs_tops.h gs_tir.h gs_tirgen.h` typed opcodes, IR, generator | `gs_vmregs.h gs_typed_exec.h gs_tvm.h gs_strobj.h` register banks, interpreter |
`gs_tbytecode.h` .gsrc format and disassembler | `gs_types.h` Value / GC | `gsc_main.cpp gsvm_main.cpp` drivers.

## Status
Supported by the typed backend today: static methods with primitive, String and array parameters/locals/returns, all arithmetic / comparison / logic / bit / shift /
cast operators, `if while for for-range foreach break continue`, static calls, `Print`/`Println`, string concatenation (`+`, `+=`), `==`/`!=`, `.Length()`, `s[i]`,
arrays of every primitive, String and arrays (`new T[n]`, `[a, b, c]`, `a[i]`, `a[i] = v`, `a[i] += v`, `a[i]++`, `a.Length`, bounds-checked, GC-managed `ArrayObj` of `Value`s).
Not yet: classes/structs/fields/virtual calls, lambdas, nullable types, static fields, mut-reference parameters, string methods, native bindings, threads/tasks.

`make test` runs `tests/typed` (7 tests, must pass) and `tests/regression` (the language-semantics suite from the previous VM; it measures coverage and is expected to fail
for features not ported yet: currently 47 of 80 pass). `old/` holds the previous pipeline as a semantics reference (see `old/README.txt`).
