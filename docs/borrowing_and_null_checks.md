# Borrowing, parameter passing and null checks (compile-time only)

None of this is a runtime feature and none of it is about memory safety: it is static object management evaluated by the
compiler (`src/gs_borrow_*.{h,cpp}`, `src/gs_null_check.{h,cpp}`). No code is generated for the checks.

## Parameter passing
| kind | passed |
|---|---|
| int, float, bool, char, String, struct | by value |
| objects, arrays | by immutable reference: fields / elements cannot be assigned through the parameter (GS0226) |
| `&T x` | readonly reference |
| `mut &T x` | mutable reference; the call site writes `mut &name` (GS0228 / GS0229) |

Calling a method of the object that changes its own state is allowed; the rule covers direct writes through the parameter.

## Local references
`mut &int health = mut &player.Health;` and `&int r = &place;` bind a name to a place (variable, field chain, element with a
literal/variable index). They are compile-time aliases: `health -= 25;` changes `player.Health`.

## Borrow rules (tracked per object and field, not per variable name)
| existing \ new | `&` | `mut &` |
|---|---|---|
| none | allowed | allowed |
| `&` | allowed | rejected (GS0222) |
| `mut &` | rejected (GS0223) | rejected (GS0221) |

`Player p2 = p;` makes `p2` and `p` the same object, so `mut &p.Hp` and `mut &p2.Hp` conflict; `p.Health` and `p.Armor` are
different fields and do not. A borrow lives until the end of the block that declared it (local references) or until the end of
the call it is passed to. Array elements are tracked per index expression. Reading or writing a field directly is not a borrow.
Errors show the active borrow and the violating one with their lines.

## Null checks (GS0240)
Member access, call or indexing on a value that may be null (`T?`, `null`, a nullable field or return type) is an error unless
written `x?.m : fallback`, `x!.m`, guarded by `if (x != null)` / `x != null && ...` / an early `return`/`throw`, or placed inside a
`try` block. Nullability is known for classes declared in the same file.

## AOT backends
`gsc --aot <name>` (`--list-aot`; `--emit-cpp` = `--aot cpp`). Backends implement `AotBackend` (`src/aot/gs_aot_backend.h`),
the C++ one is `src/aot/gs_cpp_aot.cpp`. Code is generated only after every unit (program and imported packages) passed all checks.
