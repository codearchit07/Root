# G# Ambiguity / Syntax Consistency Audit (upgrades.md TODO 3)

Performed before/during the TODO 4 (per-class output files) and TODO 5
(entry-point) implementation work, as required. Each finding follows the
requested format: (1) the ambiguous syntax/rule, (2) a concrete example,
(3) current compiler interpretation, (4) the rule change made (if any),
(5) whether it could break existing code.

---

## Finding 1 — Nested classes are not parseable at all (blocks TODO 4)

**Ambiguous/unsupported syntax:**
```
class Outer {
    class Inner {}
}
```

**Example:** the exact snippet above.

**Current interpretation:** `Parser::classDecl`'s member loop
(`gs_parser.cpp`) only recognizes a constructor, a destructor, a
`static { ... }` block, or a field/property/method/asm-method via
`parseClassMemberWith`. `parseClassMemberWith` immediately calls
`parseTypeName()`, which has no case for the `class` keyword — so a
`class` token appearing inside a class body throws "Expected class
member declaration". This is not an ambiguity in the sense of "multiple
valid readings"; it is a hard gap — the grammar simply has no production
for it yet.

**Rule change:** Added nested-class parsing as a genuinely new member
kind (`ClassMember::Kind::NestedClass`) rather than overloading an
existing one, with the "$"-flattening naming convention upgrades.md
specifies (`Outer$Inner`, `Outer$Inner$Innermost`, ...) applied
uniformly wherever the compiler/runtime names a nested class — the class
table, the constant pool's ClassRef entries, `new Outer.Inner()`-style
construction, and `.gsrc` output filenames. See TODO 4's implementation
for details.

**Could this break existing code?** No — this adds a previously-rejected
construct; every program that used to compile continues to parse
identically (nothing about non-nested class bodies changes).

**Update (v11.5.0):** the initial implementation covered nested-class
*declaration* and TYPE-position references (`new Outer.Inner()`,
`Outer.Inner variable;`) but not an EXPRESSION-level two-level dotted
chain like `Outer.Inner.staticMethod()` or `Outer.Inner.staticField` —
that's now implemented too (`RegIRGen::tryResolveStaticClassPath`,
`gs_regirgen.h`), added as a purely additive branch alongside the
existing single-level `ClassName.staticMethod()` lookup rather than
replacing it, so the already-verified single-level path is untouched.
Works to arbitrary nesting depth (verified 3 levels deep:
`A.B.C.method()`). See `examples/NestedClassesExample.gs`, which now
exercises this directly instead of documenting it as a gap.

---

## Finding 2 — A module's declared `namespace` is decorative, not verified

**Ambiguous rule:** `using Ns.File;` resolves purely by turning `Ns.File`
into a filesystem path (`<search-dir>/Ns/File.gs[rc]`) — the `namespace`
statement *inside* the resolved file is never read or cross-checked
against the path used to reach it.

**Concrete example (this was a real, live bug, not hypothetical):**
`module/json/json.gs` declared `namespace lang;` while physically living
under `module/json/`, and was reached everywhere via `using json.json;`
— the declared namespace and the resolution path disagreed, and nothing
in the compiler noticed or cared. (Fixed as part of TODO 1 — see that
checkpoint.)

**Current interpretation:** the `namespace` statement is effectively
unused metadata for resolution purposes — resolution is 100% path-based,
full stop.

**Rule change (implemented, v11.3.1):** `gsc` now emits a non-fatal
warning when a compiled file declares `namespace X;` but its own
immediate parent directory isn't literally `X` — e.g. compiling
`module/json/json.gs` back when it still said `namespace lang;` would
have printed exactly this warning at the moment someone ran `gsc` on it,
catching TODO 1's bug immediately instead of relying on it surfacing
later as a confusing "Unknown type" error somewhere else entirely. Only
a warning, never an error — this was never something upgrades.md asked
to enforce as a hard rule, and unlike TODO 5's entry-point check, wrong
here doesn't actually break anything (module resolution never reads the
namespace statement — that's the whole point of the finding). The check
only applies when the file path passed to `gsc` has a directory
component (`module/json/json.gs`, not bare `json.gs` run from inside
that directory) — the latter has no meaningful directory to compare
against and is silently skipped, matching how every example/demo file in
this project is conventionally invoked (`cd` into its own directory,
then `gsc bare_filename.gs`), so this never fires noise for ordinary
example runs; it fires specifically for module-directory-style
compilation (`gsc module/x/Y.gs`), which is exactly the scenario the
finding was about. Verified: all 12 real system/json modules (now
correctly namespaced, per TODO 1's fix) stay silent; a deliberately
mismatched test file correctly warns; the full 56-file example/demo/
try_this suite compiles with zero new warnings when invoked the
project's own conventional way, and zero regressions either way (it's
purely an added stderr print, no behavior change).

One known false-positive accepted rather than special-cased:
`try_this/json_test.gs` declares `namespace test;`, which doesn't match
its directory `try_this` — but this file was never meant to participate
in the module system at all (nothing ever resolves it via a dotted
`using try_this.json_test;` path), so the namespace is just an
unrelated internal label, not a copy/paste bug. The warning only
surfaces if someone compiles it with an explicit path from OUTSIDE
`try_this/` (`gsc try_this/json_test.gs`, not the file's own documented
`cd try_this && gsc json_test.gs`); left as-is rather than editing the
original uploaded test file's contents to silence it.

**Could this break existing code?** No — purely an additional
informational stderr message; no compilation outcome, exit code, or
runtime behavior changes.

---

## Finding 3 — Generic type args vs. less-than expression

**Ambiguous syntax:** `Foo<Bar> x;` (generic type) vs. `a < b > c;` (two
chained comparisons) — both start with `Ident '<' Ident`.

**Current interpretation:** `Parser::parseTypeName` already disambiguates
via one-token lookahead: `<` is only consumed as the start of a generic
arg list if the token immediately after it is an identifier or a
primitive-type keyword (`looksLikeTypeArgs`, `gs_parser.cpp` ~line 207).
This is a heuristic, not a full backtracking parse, but it's already
documented in-code and correctly covers every real-world case in this
project's examples (a bare `a < b` is never immediately followed by
something that only a type can be followed by, e.g. `<int>`).

**Rule change:** None — already handled at an existing, documented,
adequate level for this language's actual use.

**Could this break existing code?** N/A.

---

## Finding 4 — `Ident Ident` (var decl) vs. bare expression statement

**Ambiguous-looking syntax:** `Foo x;` could, in principle, be confused
with some other expression form.

**Current interpretation:** `Parser::stmt()` (`gs_parser.cpp` ~line 1420)
explicitly looks for `TypeKw/Ident (generic-args)? ('[' ']')* Ident
('=' | ';')` before falling through to `exprStmt()`. In practice this is
NOT actually ambiguous in G#: two bare identifiers back-to-back
(`Foo x`) can never be a valid *expression* on their own (no
juxtaposition/function-application syntax exists), so there is only ever
one legal parse. Confirmed by inspection; no rule change needed.

**Rule change:** None.

**Could this break existing code?** N/A.

---

## Finding 5 — `ClassName.member` vs. `variable.member` when a local
variable shadows a class name

**Ambiguous syntax:** `Test.value` where `Test` is *both* a declared
class name and, in the enclosing scope, a local variable name.

**Current interpretation:** `RegIRGen::compileFieldGet` (`gs_regirgen.h`
~line 3484) checks `lookupVar(name) == 0xFFFFu` (i.e. "no local variable
of this name exists") before treating the identifier as a class name for
static-field resolution — so a local variable always wins over a class
name of the same spelling. This matches the conventional C-family
behavior (a variable shadows a type name in a value position) and is
already deterministic.

**Rule change:** None — documenting the existing, working priority rule.

**Could this break existing code?** N/A.

---

## Finding 6 — Entry point hardcoded to `Program.Main` (addressed by TODO 5)

**Ambiguous/inflexible rule:** the VM always looks for a method named
exactly `Program::Main`, regardless of the source file's actual name or
which class in it is meant to be the entry point.

**Example:** `Home.gs` containing `public class Home { public static
void Main(...) }` currently has NO working entry point at all (nothing
named `Program` exists), while `Home.gs` containing `public class
Program { ... }` works, even though the filename says otherwise.

**Current interpretation:** entry-point selection is filename-blind.

**Rule change:** implemented as TODO 5 — entry class name must match the
source filename (`Home.gs` → `Home.Main(...)`), with explicit
compile-time validation (clear error if the matching class doesn't
exist, isn't public, or has no valid `static void/int Main(String[])`).
See that section for the full implementation and the compatibility
decision made for existing `Program.gs`-named files.

**Could this break existing code?** Yes — and it did. Fully implemented
and verified against all three of upgrades.md's own literal scenarios
(`Home.gs`/`Home` succeeds, `Game.gs`/`Game` succeeds, `Home.gs`
containing a mismatched `class Program { Main }` produces a hard
compiler error naming both the wrong class and the expected one). See
`examples/Home.gs` and `examples/Game.gs`.

Two real consequences surfaced during verification, both fixed:

1. **The entire module system used the exact filename-matches-its-own-
   class convention already** (`module/lang/List.gs` → `class List`,
   `module/System/String.gs` → `class String`, `module/json/json.gs` →
   `class json`, etc.) — a first draft of this rule that treated "the
   matching class exists but has no `Main`" as *always* an error would
   have made `gsc` unable to compile any of them anymore, since none of
   them (correctly) have a `Main` method. Fixed by only erroring in that
   case when there's actual evidence the file was meant to be a runnable
   program — i.e. *some* class in the file genuinely has a `Main`
   method, just not the one matching the filename. A file where nothing
   anywhere has `Main` is treated as an ordinary library, exactly as
   before. This is a deliberate narrowing of a literal reading of the
   spec, made necessary by "do not break existing code" — flagged here
   rather than silently applied.

2. **Every pre-existing example/demo file used `class Program` as its
   entry class regardless of filename** (the old, pre-TODO-5
   convention) — 54 files across `examples/`, `libs_demos/`, and
   `try_this/` needed their entry class mechanically renamed to match
   their own filename (e.g. `AnimalExample.gs` → `class animal`, `try_this/
   json_test.gs` → `class json_test`) to keep compiling under the new
   rule. Done as a scripted, verified, whole-word-only rename of the
   `class Program` declaration (and any `new Program(` self-
   construction) in each affected file — no other code touched. One file
   (`main.gs`) needed an actual rename to `MainDemo.gs`/`class MainDemo`
   since `main` is a reserved keyword and can't be a class name at all.
   Full compile+run regression suite re-verified clean afterward (0
   failures beyond the same pre-existing, unrelated environment
   constraints already noted in earlier checkpoints — missing native
   `.so`, no sandbox network access).

---

## Finding 7 — Multi-class module directories broke under per-class splitting (v11.5.1)

**Real bug, not an ambiguity**, found while recompiling every `.gs`
file under `module/` from scratch at the person's request ("there were
many path and importing related problems"). TODO 4's per-class `.gsrc`
splitting (a source file with multiple top-level classes gets one
`.gsrc` per class) was implemented and verified against flat,
top-level compiles (`Program.gs` → `Program.gsrc`/`A.gsrc`/`B.gsrc`,
all in the same directory as the invocation). It was never re-verified
against this project's actual SYSTEM MODULE layout — `module/lang/
List.gs`, `module/System/String.gs`, etc. — most of which *also* declare
multiple top-level classes (e.g. `List` + `ListIterator` +
`IndexOutOfRangeException2`), and which now silently split too, the
first time anyone recompiled them after that feature landed.

Two independent, compounding bugs surfaced:

1. **Sibling references were computed as bare names always** —
   correct for a flat top-level compile, but `module/lang/List.gsrc`'s
   sibling `IndexOutOfRangeException2` needs to be found in
   `module/lang/`, not directly under `--module-dir`. Fixed by
   computing each split file's sibling references relative to whichever
   of `--module-dir`/`--project-root` the OUTPUT directory is actually
   nested under (`gsc_main.cpp`'s `computeSiblingPrefix`), falling back
   to bare names only when the output isn't nested under either (the
   original, still-correct, top-level-compile case). Needed its own
   follow-up fix for a leading-`"./"` string-prefix mismatch between
   how `--module-dir` is conventionally spelled (`./module`) and how a
   bare output path's own directory comes out (`module/System`, no
   `./`) — same directory, different string, silently defeating the
   whole-prefix match.
2. **RegIRGen's own COMPILE-TIME module linker never chased a linked
   module's transitive dependencies at all** — distinct from (and a
   real gap compared to) `gs_reginterp.h`'s RUNTIME loader, which
   already did this correctly. This never mattered while every module
   still compiled to one bundled file (nothing transitive to chase);
   once `module/json/json.gsrc` split into 8 separate files, compiling
   `module/json/binaryreader.gs` (which references `JsonParseError`
   directly) started failing with "type 'JsonParseError' not found",
   because `using json.json;` only ever linked in the "json" class
   itself, never its listed sibling dependencies. Fixed by having
   `loadAndLinkOne` recursively link every module's own
   `importedModules` right after linking it (`linkTransitiveImports`),
   guarded by the existing `linkedModules_` set against cycles/
   redundant work.

Both fixes verified: all 12 real system/json modules (32 `.gsrc` files
across their split classes) recompile cleanly in dependency order
(`Iterable` → `String` → `Object` → everything else — also a real,
previously-undocumented compile ordering constraint, surfaced by the
same recompile); `for (x in list)` iteration (needs `ListIterator`)
works; the flagship `json_test.gs` still passes end to end. Full 57-file
example/demo/try_this suite: 0 regressions.

---

## Finding 8 — The "known 7" recurring cross-checkpoint exceptions, resolved (v11.6.1)

Every checkpoint from TODO 4 onward reported the same 7 example files as
"failing" in the automated regression sweep, always explained away as
either pre-existing environment gaps or test-harness artifacts. On
request, each was individually run the way its own header comment
documents, rather than the sweep script's uniform (and, for these
specific files, wrong) invocation:

1–2. **`Binding.gs` / `BindingRegvm.gs`** — genuinely never runnable
   under plain `gsvm` (it has no native bindings registered at all);
   both need the project's own `regbindings_demo` host binary, which
   just needed building (`make regbindings_demo`) and one real
   `unrequested fix`: it called `RegIRGen::compile()` without
   `setSourceFileName`, so TODO 5's entry-point rule fell back to
   looking for a class literally named "Program" — which broke the
   moment these two files' entry classes were renamed to match their
   own filenames as part of TODO 5's project-wide rollout. Fixed by
   having `regbindings_demo.cpp` adopt the exact same convention
   `gsc_main.cpp` uses. Both now run and produce full, correct native-
   binding output (vectors, structs, enums, bound classes).
3. **`NativeExample.gs`** — needed its own plugin actually built
   (`g++ ... -shared -fPIC -o libmyplugin.so src/native_plugin.cpp`,
   exactly as the file's own header instructs) and placed somewhere
   `System.load()`'s search path finds it. Built and copied alongside
   both `gsc`/`gsvm` and into `examples/`; runs correctly end to end
   (math, strings, arrays, struct interop, exceptions).
4. **`SocketClientExample.gs`** — needs its server counterpart
   (`SocketServerExample.gs`) running first, in a separate process,
   exactly as documented; loopback TCP works fine in this sandbox
   (verified independently via `SocketEchoExample.gs`, and directly
   by running server+client as two real separate `gsvm` processes).
5–7. **`UseWildcardExample.gs` / `using_as_example.gs` /
   `ImportedFieldsExample.gs`** — never actually broken; each
   documents in its own header that it needs `--project-root`/cwd set
   to its own source directory (they use relative-path `using X from
   "./subdir/"` imports, which — by existing, documented design —
   resolve against the project root, not wherever a caller happens to
   write output). The recurring "failure" was purely an artifact of
   this session's own automated regression-sweep script always using
   an isolated `/tmp` output directory as `--project-root`, which was
   never where these files' relative imports actually live. No compiler
   change needed; verified by running each exactly per its own
   documented instructions.

---

## Feature — `@inline` method attribute (v11.7.0)

Not an ambiguity finding — a new feature, logged here for continuity
with the rest of this document's running history.

A method decorated `@inline` whose entire body is exactly one
`return <expr>;` (no locals, no control flow) is substituted directly
at eligible call sites instead of emitting a real `CallStatic`/
`CallVirtual` — verified by disassembly (`Main`'s compiled code for
`add(3, 4)` shows `LdcInt 3`, `LdcInt 4`, `Add`, nothing else; no call
to `add` exists anywhere in the output).

Implementation: a pre-pass (`RegIRGen::collectInlineCandidates`) scans
every `@inline`-eligible method's signature and return-expression AST
*before* any method body is compiled, so inlining works regardless of
which method happens to be declared/compiled first. At a call site,
`tryInline` binds each parameter (and `this`, for instance methods) as
a temporary local-variable alias for the already-compiled argument
register via the existing scope mechanism, then compiles the return
expression directly — reusing the normal expression compiler rather
than a separate substitution engine. Guarded against infinite recursion
(an `@inline` method calling itself, directly or transitively, falls
back to a normal call instead of hanging the compiler). Wired into all
three call shapes: `ClassName.method(...)`, nested `Outer.Inner.
method(...)`, and an implicit same-class call with no receiver at all.
An `@inline` method is still compiled as a normal callable function
too — inlining only adds a faster path at eligible call sites, it never
removes the real function (needed for e.g. a call site that doesn't
qualify, such as one using named/default arguments).

See `examples/InlineExample.gs`.

## Feature — extended `Math` builtin surface (v11.7.0)

`Math` was already a recognized builtin namespace (like `System`) with
five functions (`sqrt/floor/ceil/abs/pow`). Extended to match the
common core of `java.lang.Math`/`System.Math`/Python's `math` module:
`sin/cos/tan/asin/acos/atan/atan2`, `log/log10/log2/exp/cbrt`,
`round/sign/min/max/clamp`, `toRadians/toDegrees`, `hypot`, and
`PI()`/`E()` as zero-argument calls (not genuine fields — GScript has
no namespace-field-access mechanism yet; a real `Math.PI` would need
one built specifically for this, which felt like overreach for two
constants). See `examples/MathApiExample.gs`.

---

## Feature — `System.Console` module (v11.8.0)

New file `module/System/Console.gs`. A thin GScript wrapper class
around the existing `System::println`/`System::print`/`System::input`
builtin calls (no new interpreter/VM support needed — those already
did the real stdin/stdout work), giving C#-style `Console.WriteLine`/
`Console.ReadLine` naming, deliberately PascalCase to match C#'s own
Console class exactly. Real constraint found and worked around: this
language resolves method overloads by ARITY ONLY, not by parameter
type, so a true C#-style `WriteLine(int)`/`WriteLine(double)`/
`WriteLine(bool)` family (all arity 1) is impossible here — each
primitive type gets its own distinctly-named method instead
(`WriteLineInt`/`WriteLineDouble`/`WriteLineBool`/etc.), with
`WriteLine(String)` as the single primary overload of that name.
Includes parsed-input convenience wrappers (`ReadInt`/`ReadDouble`/
`ReadLong`, with and without a prompt) built on `String`'s own existing
`parseInt`/`parseDouble`/`parseLong`. See `examples/ConsoleExample.gs`.

## Feature — extended `String`/`Object` APIs (v11.8.0)

**`String`** (`module/System/String.gs`): `trimStart`/`trimEnd`
(one-sided versions of the existing two-sided `trim`), `replaceFirst`
(literal-first-occurrence only — no regex engine exists in this
project), `lastIndexOfFrom` (backward-search counterpart to the
existing `indexOfFrom`), `insert`/`remove` (C#-style), `toCharArray`
(Java-naming alias for the existing `toChars`), `joinAll` (array-based
join, alongside the existing fixed-2-argument `join`), `format`
(simple non-regex `{0}`/`{1}` template substitution, two fixed-arity
overloads rather than variadic — this language has no varargs),
`valueOfInt`/`valueOfLong`/`valueOfDouble`/`valueOfBool`/`valueOfChar`
(Java's `String.valueOf` static overloads, split into distinctly-named
methods for the same arity-only-overload reason as `Console` above),
and character-classification statics (`isDigitChar`/`isLetterChar`/
`isUpperCaseChar`/`isLowerCaseChar`/`isWhitespaceChar`/
`isAlphanumericChar` — Java's `Character` class collapsed into `String`
since no separate `Character` class exists in this project).

**`Object`** (`module/lang/Object.gs` — the implicit root of every
class, auto-linked into every compilation, touched with extra care):
two new STATIC methods only, added below everything else, changing
nothing about virtual dispatch or any existing method — `referenceEquals`
(C#'s static `Object.ReferenceEquals`, always identity comparison,
bypassing any overridden instance `equals()`) and `equalsStatic`
(C#'s static `object.Equals(object,object)`, null-safe: true if both
null or same reference, false if exactly one is null, otherwise
defers to the first argument's own possibly-overridden `equals()`).

See `examples/StringObjectApiExample.gs`. Full 61-file example/demo/
test suite (including the two new example files) recompiled clean;
`try_this/json_test.gs` reverified end to end since `Object.gs`
underlies every single class in the language.

---

## Feature — `lang.Arrays` and `lang.Random` modules (v11.9.0)

**`lang.Arrays`** (`module/lang/Arrays.gs`): Java's `java.util.Arrays`/
C#'s `System.Array` static helpers for GScript's plain built-in
arrays. Per-element-type methods (`sortInts`/`sortDoubles`/
`sortStrings`, `binarySearchInts`, `fillInts`/`fillDoubles`,
`copyOfInts`/`copyOfDoubles`, `equalsInts`, `reverseInts`,
`maxInts`/`minInts`/`sumInts` and their `Doubles` counterparts,
`indexOfString`/`containsString`, `toStringInts`/`toStringDoubles`/
`toStringStrings`) rather than one generic method — matching how
Java's own `Arrays` class already works (no generics over primitives
there either), made mandatory here by the arity-only-overload
constraint already documented for `Console`/`String`. Covers
`int[]`/`double[]`/`String[]` (this project's most common element
types), not exhaustively every primitive type.

**`lang.Random`** (`module/lang/Random.gs`): a pure-GScript xorshift32
PRNG — no interpreter/VM changes needed at all, since it's built
entirely from existing language features (bitwise `^`/`<<`/`>>`,
`System::timeMilli()` for a time-based default seed). Explicitly NOT
cryptographically secure, matching the same caveat `java.util.Random`
and Python's `random` module carry themselves. `nextInt()`/
`nextInt(bound)`/`nextIntRange(lo,hi)`/`nextDouble()`/`nextBool()`, plus
a Fisher-Yates `shuffleInts(int[])`. Verified reproducible: same seed
→ identical sequence across separate `Random` instances.

See `examples/ArraysExample.gs` and `examples/RandomExample.gs`.

## Feature — private field-access enforcement (v11.9.0)

Closes the gap identified in the TODO 2 checkpoint's own "unrequested
finding" (field access had no compile-time visibility check at all,
anywhere, for any class). A field declared WITHOUT `public` (private by
this language's own "private by default" rule) accessed from outside
its exact declaring class is now a compile error (`E0107`), naming both
the field and its owning class.

Implementation: `gs_sema.h` now tracks, per class, which of its OWN
declared fields (not inherited ones) are private
(`classPrivateFieldNames`), and `analyseField`'s existing member-exists
check gained a sibling branch — when the member DOES exist,
`findPrivateFieldOwner` walks the same className-then-ancestors chain
member-existence checking already uses, stopping at the first class
that actually declares the field (matching real field-shadowing:
binds to the most-derived declaration, not some further base class's
same-named field) and reporting whether that declaration is private.
Rejected unless `ctx_.currentClass` (already-tracked) equals the
declaring class exactly.

Deliberately **strict private**, not `protected` — a subclass's own
methods accessing a private field it inherited from its base class are
rejected too (verified directly), matching Java/C#'s actual `private`
semantics rather than a looser "family access" rule; this project has
no separate `protected` enforcement anywhere else to be consistent
with either way.

Verified: legitimate access (public fields, private fields accessed
from within their own declaring class's methods, including through
inherited public accessor methods) still compiles and runs correctly;
illegitimate access (private field from an unrelated class, private
field from a subclass) is correctly rejected with a clear error citing
both the field and its owning class. Full 61-file example/demo/test
suite and all 15 modules (many with private fields internally, e.g.
`List`/`Dictionary`/`StringBuilder`) recompiled clean — nothing in this
project's own existing code was relying on the gap. See
`examples/PrivateAccessExample.gs`.

---

## Bug fixes — null dereference and missing-method errors (v11.9.1)

Two real, reported bugs, both fixed:

**1. Null dereference was uncatchable.** Accessing a field, calling a
method, or indexing through a `null` value threw a raw C++
`runtime_error` ("field access on a non-object value") that never
matched anywhere in `inferExcTypeFromMessage`'s classification list
(despite `NullReferenceException` already being a recognized built-in
exception type), so it always surfaced as an uncatchable crash instead
of a normal, catchable GScript exception. Root cause was actually two
layered bugs: the error message never contained the word "null" at
all (so even if it HAD been catchable-shaped, it would've classified
as the generic `Exception`), and a first attempt at fixing that by
checking `!v.obj` before checking `v.type` was itself unreliable — a
`VT::Null` value's `obj` field lives inside a tagged union shared with
every primitive type's storage (`gs_types.h`), so its bytes aren't
guaranteed to be zero for a null value; only `type` is a plain,
always-correctly-set field. Fixed by checking `v.type == VT::Null`
first, and giving the message the word "null" so it classifies
correctly. Verified: field access, method calls, and array
indexing/length through a null reference all now throw a properly
catchable `NullReferenceException`; a `try`/`catch` around each
continues normal execution afterward. See
`examples/BugFixesExample.gs`.

**2. Calling a nonexistent method on a class produced a misleading
"undeclared identifier" error, naming the wrong thing.**
`Foo.thisMethodDoesNotExist()` (where `Foo` is a perfectly real,
declared class) failed with `"undeclared identifier 'Foo'"` — as if
the CLASS were unknown, when the actual problem is a missing or
misspelled METHOD. Root cause: `compileCall`'s static-call resolution
loop (and its nested-class counterpart) walked the full base-class
chain looking for a matching method and, on failure, simply fell
through the whole `if` block silently instead of reporting the failure
— execution continued to generic expression compilation on the bare
class-name identifier, which (correctly, but unhelpfully) failed
because a CLASS NAME is not a valid stand-alone expression. Fixed by
throwing a specific, accurate error the moment the chain walk is
exhausted without a match: `"class 'Foo' has no static method
'thisMethodDoesNotExist' matching this call's arguments (checked 'Foo'
and its base classes)"` — for both the single-level (`Foo.method()`)
and nested-class (`Outer.Inner.method()`) call forms. Since the OLD
code path never actually succeeded in this case either (it always
failed one way or another), this is a pure error-message-quality fix
with no change to which programs compile successfully.

**Unrequested, closely-related fix found while diagnosing #2:**
`FieldExpr.line` was never set at the two most common construction
sites in the parser (plain `.field` and `->field`; only the newer
`?.field` null-coalescing form already set it correctly) — meaning
EVERY compiler error anywhere that reports a FieldExpr's line number
(including both the pre-existing "Unknown member" warning and the two
new errors above) printed `line 0` instead of the real source line.
Fixed at both remaining construction sites.

Full 64-file example/demo/test suite and all 15 modules recompiled
clean; existing exception-handling examples (`Bank.gs`'s insufficient-
balance check, `TupleExample.gs`'s deliberate out-of-range access)
re-verified still throwing/catching correctly, confirming these fixes
didn't disturb the exception-handling mechanism generally.

---

## Bug fix — built-in exception types had no catchable parent relationship (v11.9.2)

Follow-up to v11.9.1's "make NullReferenceException catchable" work:
`NullReferenceException` (and every other built-in exception type —
`ArithmeticException`, `DivisionByZeroException`,
`IndexOutOfBoundsException`, `NumberFormatException`) could only be
caught by its own EXACT name. `catch (Exception e)` — the normal,
expected "catch anything" pattern — silently failed to match any of
them, letting the exception propagate uncaught right past such a
catch block.

Root cause: these built-in types are deliberately never compiled as
real GScript classes anywhere (`gs_regirgen.h`'s own comment: "never
declared as real classes anywhere... resolved specially at VM runtime
by name alone") — which meant none of them had ANY parent
relationship recorded in either place the runtime's `isInstanceOf`
ancestor-walk actually consults (`classByRef_` for real compiled
classes, `nativeBaseClasses_` for native-plugin classes). Fixed by
registering each one's parent in `nativeBaseClasses_` — the same
registry a native plugin class's base normally uses, since these
built-ins are conceptually the same "not a real compiled class, but
still has a real parent" situation — in `RegInterp`'s constructor:
`ArithmeticException`/`NullReferenceException`/
`IndexOutOfBoundsException`/`NumberFormatException` all chain directly
to `Exception`; `DivisionByZeroException` chains through
`ArithmeticException` first (closest to Java's own
`ArithmeticException("/ by zero")` relationship), which itself then
chains to `Exception`.

Verified: all 9 combinations of null-dereference access pattern ×
catch-by-exact-type now pass; `catch (Exception e)` now genuinely
catches a null dereference, a division by zero, AND an
out-of-bounds array access, all in the same program; `catch
(ArithmeticException e)` catches a division by zero too, not just its
own exact name. Full 65-file regression suite re-verified clean. See
the updated `examples/BugFixesExample.gs`.

---

## Bug hunt — four more real bugs found and fixed (v11.9.3)

A targeted sweep across exception handling, casting, static
initialization, null handling, and array defaults (finally blocks,
multi-catch ordering, invalid casts, and `instanceof` were all checked
and found correct — no bugs there). Four real bugs found:

**1. Negative array index reported a nonsensical huge number.**
`arr[-1]` produced `"Array index out of bounds: 18446744073709551615"`
instead of `-1` — `ArrayObj::at()` took an unsigned `size_t`, so every
call site cast the genuinely-signed GScript index to it BEFORE the
bounds check ever saw it, silently wrapping a negative value around to
a huge unsigned number. The bounds check itself was always safe (a
wrapped-around huge value is still correctly rejected as "too large",
so no actual out-of-bounds memory access was ever possible) — purely
an error-message-quality bug. Fixed by taking the original signed
index and checking `i < 0` explicitly before any unsigned comparison.

**2. String concatenation with `null` crashed instead of producing
`"null"`.** `"value: " + someNullString` threw an uncaught
`NullReferenceException` from inside `String.concat`'s own
`other.length()` call, instead of the behavior every mainstream
language with a `+`-concatenation operator has (Java, C#, JavaScript,
Python's f-strings): concatenating with a null/None value produces the
literal text `"null"`. Fixed in `String.operatorAdd` by substituting
`"null"` for either side before calling `concat()`.

**3. Several array element types didn't zero-initialize.**
`new double[3]` (and `float32[]`/`int8[]`/`int16[]`/`int32[]`/
`uint8[]`/`uint16[]`/`uint32[]`) showed `null` for every element
instead of the correct numeric zero. Root cause: `Parser::
parseTypeName` internally spells several primitive keywords as
explicit-bit-width alias strings — `double` specifically becomes
`"float64"`, not `"double"` — but `RegIRGen::typeDescriptor` (which
maps a type name to the single-character descriptor the array-default-
value lookup keys off of) never recognized any of these aliases, so it
fell through to the "assume this is a class name" fallback, producing
a descriptor `defaultForDescriptor` didn't understand and silently
defaulting to `null` instead of the correct zero value. Fixed by
adding all eight missing aliases to `typeDescriptor`, mapped to their
closest existing single-character descriptor (`uint8`/`uint16`/
`uint32` all share `'U'` — there's no narrower unsigned descriptor
currently in this format).

All three verified directly; full 65-file example/demo/test suite and
all 15 modules recompiled clean, 0 regressions (same 7 pre-existing
environment/harness-only cases as every prior checkpoint). See
`examples/BugHuntExample.gs`.

---

## Performance fix — `lang.Dictionary` was O(n) per operation, not a real hash table (v11.10.0)

Reported directly by the person with a real benchmark: a Collatz-
chain-length cache keyed by `int`, run through `Dictionary<int,int>`.
Python's equivalent `dict`-based version: **0.08s** for `limit=100000`.
The GScript version: **did not finish in over 60 seconds** for the same
input. Root cause, confirmed directly in `lang/Dictionary.gs`'s own
pre-existing doc comment: *"Backed by a simple growable array of
key/value pairs — O(n) lookup... If you need genuine O(1) average-case
lookup, that would require a native hashing backend... which doesn't
exist yet."* Every `get`/`put`/`containsKey`/`remove` call did a linear
scan over every entry — the benchmark calls these roughly `O(limit)`
times total, so what should be near-linear overall work became
`O(limit^2)`.

**Why this needed a genuine VM-level fix, not just a GScript-side
rewrite:** the natural fix — hash each key via `key.hashCode()` — runs
straight into a separate, real gap: boxing a bare primitive like `int`
into `Object` isn't fully wired up in this language yet (confirmed
directly: `Object o = someInt; o.hashCode();` fails outright with a
type-mismatch error), and the Collatz benchmark's key type is exactly
that — a bare `int` used as a generic type parameter. Since `==`
already handles primitive/object equality uniformly at the VM level
regardless of that same boxing gap, a matching generic hash primitive
was added the same way: `System::hashOf(value)` (`gs_reginterp.h`),
computing a real hash directly from a raw `Value` for every primitive
type plus strings (using the EXACT same polynomial algorithm
`String.hashCode()` already uses, so a `String` key hashes identically
whether GScript calls `.hashCode()` on it directly or this native path
computes it internally) and falling back to pointer identity for other
object references.

`lang/Dictionary.gs` was then rewritten from array+linear-scan to a
real separate-chaining hash table (16 initial buckets, doubling +
full rehash at load factor 0.75 — the same threshold Java's `HashMap`
defaults to), keeping the exact same public API (`put`/`get`/
`getOrDefault`/`containsKey`/`remove`/`size`/`isEmpty`/`clear`/
`operator[]`/`Iterable<Tuple>`) so nothing calling `Dictionary` needed
to change. One documented, intentional behavior change: iteration
order is now bucket order, not insertion order — the same "don't rely
on iteration order" caveat every real hash table (Java's `HashMap`,
Python's pre-3.7 `dict`) documents; `keyAt(i)`/`valueAt(i)`
positional-index methods were removed since "the entry at position i"
isn't a meaningful concept for a hash table (nothing in this project's
own examples/tests used them).

**Results:** the person's exact benchmark, `limit=100000`: **60+s
timeout → 1.8–2.0s**, producing the verified-correct answer (`77031`,
chain length `350`) — matching Python's own output exactly. Scaling is
now correctly near-linear (`limit=1000`: 0.02s, `10000`: 0.15s,
`100000`: 1.8s) instead of quadratic. All 6 existing files using
`Dictionary`/`HashMap` re-verified correct (including a 100-entry
stress test forcing multiple resizes, all values checked). Full 66-file
regression suite and all 15 modules recompiled clean — 0 regressions.
See `examples/CollatzBenchmark.gs`.

---

## Performance fix — project-wide sweep for the same O(n)-hidden-in-O(1)-looking-code pattern (v11.11.0)

Following the `lang.Dictionary` fix, did the same systematic check
across every module: any function that LOOKS like it does one thing
per element, but actually does O(current-accumulated-size) work per
call, turning what should be O(n) into O(n²). Six real instances
found and fixed:

**1. `StringBuilder.toString()`** — ironically had exactly the O(n²)
pattern its own header comment says it exists to avoid:
`result = result + this.parts[i];` in a straight loop, copying the
entire accumulated result again on every part. `append()` itself was
always fine (O(1) amortized List insertion) — only the final join was
broken. Fixed with a pairwise (tournament-style) merge: repeatedly
combine adjacent pairs into a half-as-long list of larger strings
until one remains. Each round copies every byte once; O(log n) rounds
→ O(total length × log n) instead of O(total length × n). Verified:
20,000 appends in 0.54s, 40,000 in 0.82s (sub-linear time growth for
2× input — confirms the fix, not just "still slow but less so").

**2. `lang.Arrays`' `sortInts`/`sortDoubles`/`sortStrings`** — plain
O(n²) insertion sort. Upgraded to quicksort with median-of-three pivot
(avoids the classic O(n²) worst case on already-sorted/reverse-sorted
input a naive first-element-pivot quicksort would hit) and an
insertion-sort fallback below 16 elements (the standard
"introsort-lite" hybrid). Recurses into the smaller partition and
loops into the larger one, bounding stack depth at O(log n) even
adversarially. Verified correct on random, sorted, reverse-sorted,
all-duplicate, empty, and single-element inputs; 20,000 random ints
sorted in 0.08s.

**3. `JsonValue.addArray()`** — created a brand-new array one element
larger and copied every existing element into it, on every single
call. O(n) per append, O(n²) to build an n-element array. Switched the
internal storage from a raw `JsonValue[]` to `lang.List<JsonValue>`
(already properly amortized-doubling), making `addArray` O(1)
amortized. Purely an internal representation change — `addArray`/
`getArray`/`length`'s public signatures are unchanged.

**4. `JsonDictionary`** (json.gs's own separate, hand-rolled map,
predating the `lang.Dictionary` fix) — same O(n)-linear-scan problem
`lang.Dictionary` used to have, PLUS a worse bug on top: a fixed
capacity at construction that **silently dropped** any key added past
it (`if (this.count >= this.cap) return;`) — real, silent data loss
for any JSON object with more than 16 keys, not just a performance
bug. Replaced with `lang.Dictionary<K,V>` (the real hash table), with
a parallel `objectKeys` list preserving insertion order so the
existing positional `objectKeyAt(i)`/`objectValueAt(i)` API — used
externally by `module/json/binarywriter.gs` — keeps working unchanged.
`JsonDictionary`/`JsonPair` classes left in place, unremoved, in case
external code depends on them directly, with a note that `JsonValue`
no longer uses them internally.

**5. `json.stringify()`** — recursively RETURNED a plain String at
every level, built via `result += ...` once per array/object element:
O(n²) in the number of siblings at any one level, compounding across
nesting depth. Restructured into an append-only recursive helper
(`stringifyInto`) that writes directly into ONE shared `StringBuilder`
for the whole document; the public `stringify(val)` is now a one-line
wrapper that creates the builder, recurses, and joins once at the end
— true O(total output size) instead of O(n²) per level.

**6. `String.repeat`/`padLeft`/`padRight`** — the exact same
`result = result.concat(s)` loop pattern, confirmed severely broken
directly: `"x".repeat(4000)` triggered an `OutOfMemoryError` after
~15 seconds from the sheer volume of intermediate garbage. Rewritten
using binary-exponentiation-style doubling (the same trick fast
integer power algorithms use) — O(log count) concatenations whose
total copied bytes sum to O(final output length), genuinely optimal.
`padLeft`/`padRight` now generate exactly enough padding via the fixed
`repeat()` rather than one `pad`-length chunk at a time. Verified:
`"x".repeat(4000)` now completes in 0.077s (was: OOM crash).

**`escapeString`/`parseString`** (JSON escaping/unescaping) also
converted from character-by-character `result = result + c` to
`StringBuilder` accumulation, for the same reason as fix #1.

All six independently verified correct via targeted test cases
(including worst-case inputs for the sort and edge cases for repeat/
pad) before being accepted. Full 67-file example/demo/test suite and
all 15 modules recompiled clean — 0 regressions (same 7 pre-existing
environment/harness-only cases as every prior checkpoint). The
person's own original Collatz benchmark re-verified still correct and
fast (77031/350, ~1.8s) after this additional pass.

**Open item, disclosed rather than silently left out:** JSON parsing
of documents with many small string values (e.g. an array of a few
hundred small objects) still shows noticeably super-linear scaling
even after all six fixes above — isolated testing ruled out
`List.add`, `Dictionary.put`, `JsonValue` construction, and raw
allocation volume individually (each independently verified fast at
matching scale), but the interaction wasn't fully root-caused within
this pass. This project's own interpreter has a documented, known
limitation directly relevant here — GC auto-collection is disabled
for the whole VM lifetime (`gs_reginterp.h`'s own header: *"NOT fine
for long-running production processes, which is exactly why this is
called out rather than left implicit"*) — but a raw-allocation-volume
test (200,000 small object allocations in 0.76s) didn't show the same
degradation, so that alone doesn't fully explain it either. Flagged
honestly as unresolved rather than claimed fixed; does not affect the
originally-reported Dictionary-based benchmark, which is now
genuinely fast end to end.
