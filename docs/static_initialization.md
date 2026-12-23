# Static initialization

Static field initializers, static properties' initializers and `static { }` blocks of a class form that class's
initializer (`.cctor`). They run in **declaration order** (a block runs after the fields declared before it).

## VM
* **Lazy, once per VM instance**: on the first `new`, static method call, static field read/write of the class, or
  when it holds the entry point (before `Main`). The base class is initialized first.
* Per-class state: Uninitialized → InProgress → Done | Failed. State lives in the VM instance, so isolated VMs never share it.
* **Circular use**: a class touched while its own initializer runs does not recurse; it sees the values assigned so far
  and the field defaults (null / 0 / false) for the rest. (`CA.X = CB.Y + 1; CB.Y = CA.X + 1` → `CA.X == 2, CB.Y == 1` when `CA` is used first.)
* **Exceptions**: the exception reaches the first user of the class unchanged. The class is then *Failed*: every later
  use throws `StaticInitializationError: static initializer of class 'X' failed earlier: <original message>`.
* An unset static reads as its type's default, not `0`.
* Once a class is initialized, the instruction caches the static slot: no further checks (≈3.7× faster repeated static access than before).
* Old `.gsrc` files with a global `$staticInit()V` still run it at startup (compatibility).

## AOT (`gsc --emit-cpp`)
* Initializers run in the class's `__static_init()` (never as C++ dynamic initialization before `main`, where the GC does not exist yet).
  Same declaration order; state flag per class (0/1/2) gives the same circular behaviour.
* Dependencies are initialized on demand before the statement that mentions them.
* **Difference**: AOT initializes every class eagerly at program start (declaration order); the VM does it lazily. An initializer that
  throws is fatal at startup in AOT (the VM lets the program catch it). Generic classes keep the previous per-instantiation behaviour.

## Escape sequences (lexer)
One decoder (`gsDecodeEscape` in `gs_lexer.h`) serves char, string and interpolated-string literals:
`\n \r \t \\ \' \" \0 \a \b \f \v`, `\xHH` (exactly 2 hex digits), `\uHHHH` (exactly 4), upper/lower case.
`\xHH` / `\uHHHH` denote a Unicode code point and are written as UTF-8 in strings. Malformed `\x` / `\u` are compile
error `GS0010`; an unknown escape still stands for the character itself.
