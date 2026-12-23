# GScript Register VM — Native Binding API

This documents `gs_regbindings.h`'s `Class::bind*` API: how to expose a
real C++ type (its constructors, fields, operators, methods,
properties, constants, and enums) to GScript source running on the
register VM, and exactly how each binding is reached at runtime.

Full worked example: `regbindings_demo.cpp` (C++ side) + `BindingRegvm.gs`
(GScript side), using a `Vector3`/`Node3D`/`Collider` mini game-engine API.
`examples/Binding.gs` is a second, near-identical GScript example against
the exact same `regbindings_demo.cpp` bindings — run it the same way
(`./regbindings_demo examples/Binding.gs`) — that additionally shows a
GScript-level operator-overloaded class (`Vector2`) side by side with the
native-bound `Vector3` for comparison.

## How it fits together

```
 C++ type (Vector3, Node3D, ...)
        │  Class::bind*(...)          <- called once, before compiling anything
        ▼
 gs_regbindings.h queues            (static vectors of registration entries)
        │
        │  RegInterp vm(compiledProgram);
        │  Class::applyTo(vm);        <- flushes the queues into vm's registries
        ▼
 RegInterp's native registries:
   nativeClasses_        classRef -> isStruct
   nativeCtors_          "classRef#arity" -> handler
   nativeMethods_        "classRef::name" -> handler   (methods, statics, enum
                                                          members, and property
                                                          get_X/set_X all share
                                                          this one registry)
   nativeFieldGetters_/
   nativeFieldSetters_   "classRef::field" -> handler
   nativeOperators_      "classRef::operatorXx" -> handler
```

A bound instance is an ordinary `StructObj` (the same runtime object a
plain GScript class instance uses) whose native payload is either a
type-erased owning `shared_ptr` (`StorageType::VM`, from `wrapNative`/
`bindConstructor`) or a non-owning raw pointer into memory the host
application owns (`StorageType::Native`, from `wrapNativeRef` — see
below; this is the piece you need for embedding in a game engine that
manages its own object lifetimes). This is why bound objects flow
through the VM's existing `NewObj`/`LdFld`/`StFld`/`CallVirtual`/
arithmetic paths — RegInterp's dispatch code checks the native
registries as a *fallback*, after checking for a normal compiled
GScript class, rather than needing a second parallel object model.

## Naming: C++ registrations must match the `.gs` declarations

Names follow the language's C#-style convention: **members registered from C++ are PascalCase**
(`bindField<Vector3>("X", ...)`, `dec_Method("Length", ...)`, `bindProperty<T, V>("Position", ...)`,
`registerNativeMethod(cls, "MultiplyAdd", ...)`), and the matching `native` declaration in the
`.gs` file uses exactly the same spelling (`public native float X;`, `public native float Length();`).
`bindProperty("Position", ...)` registers the accessor pair `get_Position` / `set_Position`, so the
script can write `node.Position = ...`. `tools/migrate_cpp_names.py` updates older registrations.

## Binding a generic method

A generic script method

```
public T First<T>(T a, T b) { return a; }
```

can be implemented natively. Declare it `native` with its type parameters:

```
public native class Util {
    public native Util();
    public native T First<T>(T a, T b);
    public native String Describe<K, V>(K key, V value);
}
```

Type arguments are erased (as for generics in script), so the native side is **one** ordinary C++
member function in which every `T` is a `Value` (`GSMarshal<Value>` passes values through
untouched) — bound with the usual `bindMethod`:

```cpp
struct Util {
    Value  First(Value a, Value /*b*/) { return a; }                      // T First<T>(T a, T b)
    string Describe(Value key, Value value) {                              // string Describe<K,V>(K, V)
        return RegInterp::toDisplayString(key) + "=" + RegInterp::toDisplayString(value);
    }
};

Class::bindClass<Util>("Util");
Class::bindConstructor<Util>("()");
Class::bindMethod(dec_Method("First",    "<T>(T,T)->T"),        &Util::First);
Class::bindMethod(dec_Method("Describe", "<K,V>(K,V)->string"), &Util::Describe);
```

Inspect an argument's concrete type with `v.type` (`VT::Int`, `VT::Float`, `VT::String`, ...) and
`v.toNumber()`; return an argument unchanged to return "the same `T`". The same native method
serves every call site: `u.First<int>(10, 20)`, `u.First<String>("a", "b")`. Runnable demo:
`binding/generic_demo.cpp` + `binding/GenericDemo.gs`.

## `[Export]` fields — the host supplies a field's value

Mark a script field `[Export]` and the host can provide its value:

```
public class Test {
    [Export]
    float baseY = 8.0f;
}
```

When a `Test` is constructed the VM first stores the script's value (`8.0f`), then **asks the
host** for a value for `Test.baseY`:

* the host supplies one -> the field becomes the host's value (converted to the field's declared
  type, so an `int` given for a `float`/`double`/`bool` field is coerced);
* the host declines (`std::nullopt`) or has nothing bound -> the field keeps the script's value.

Fields without an initializer work too (they keep the type's default if the host declines).
`[Export]` applies to instance fields of any visibility; static fields are not asked.

```cpp
// per field, typed — return std::nullopt to decline
Exports::bind<float>("Test", "baseY", []() -> std::optional<float> { return 12.5f; });
Exports::bindValue<double>("Test", "speed", 2.5);                    // a fixed value

// per field, with the Request (class, field, declared type, the object being built, the script value)
Exports::bindDynamic("Enemy", "health", [&](const Exports::Request& r) -> std::optional<Value> {
    return marshalToValue(100 + spawned++);
});

// catch-all for every [Export] field without a per-field binding (e.g. a scene/config loader)
Exports::bindProvider([](const Exports::Request& r) -> std::optional<Value> {
    if (r.className == "Test" && r.fieldName == "title") return marshalToValue(string("from-host"));
    return std::nullopt;
});

Class::applyTo(vm);
Exports::applyTo(vm);      // before running any script code
```

Mechanically the compiler emits, right after the field's initializer in each constructor, a call to
the built-in `System.__ExportField(this, className, fieldName, typeName)`, which consults the bindings
above. Runnable demo with seven checks: `binding/export_demo.cpp` + `binding/ExportDemo.gs`
(`make run-export-demo`).

## Setup boilerplate

```cpp
#include "gs_regbindings.h"
#include "gs_regirgen.h"
#include "gs_lexer.h"
#include "gs_parser.h"

// 1. Register bindings (any time before step 3)
Class::bindStruct<Vector3>("Vector3");
// ... more bind* calls ...

// 2. Parse + compile GScript source
Lexer lex(source); auto tokens = lex.tokenize();
Parser parser(tokens); auto stmts = parser.parseProgram();
RegIRGen gen; RProgBC prog = gen.compile(stmts);

// 3. Construct the VM, THEN flush bindings into it, THEN run
RegInterp vm(move(prog));
Class::applyTo(vm);   // must come after constructing vm, before run()
return (int)vm.run();
```

`Class::applyTo` must run after `RegInterp vm(...)` is constructed
(bindings are registered *into* a specific VM instance's registries)
and before `vm.run()`/`vm.callByName(...)` (or the GScript code will
hit "unresolved call target" for anything native).

## The API, one call at a time

### `Class::bindClass<T>(name)` / `Class::bindStruct<T>(name)`

Registers `T`'s GScript-visible name and records whether it's
conceptually a reference type (`bindClass`) or value type
(`bindStruct`). Must be called before any other `bind*<T>(...)` call
for that type — everything else looks up `T`'s registered name.

```cpp
Class::bindStruct<Vector3>("Vector3");   // value-type-ish
Class::bindClass<Node3D>("Node3D");      // reference-type-ish
```

**Known limitation:** the register VM's codegen (`gs_regirgen.h`)
doesn't yet have true GScript-side struct semantics of its own (`struct`
declarations are still on that file's deferred list), so `bindStruct`
vs `bindClass` doesn't yet produce different copy-vs-reference behavior
at GScript call sites — both currently behave like reference types.
The distinction is recorded now so bound structs get correct value
semantics automatically once GScript's own struct codegen lands,
without needing to re-bind anything.

### `Class::bindConstructor<T, Args...>(signature)`

```cpp
Class::bindConstructor<Vector3, float, float, float>("(float,float,float)");
```

Reachable from `new Vector3(1.0, 2.0, 3.0)` in GScript. **Why explicit
template arguments instead of a function pointer:** C++ has no way to
form a pointer to a constructor (`&Vector3::Vector3` isn't valid C++),
so the parameter types are given as template arguments instead. The
`signature` string is documentation only (shown in error messages);
it isn't parsed.

You can register multiple constructors for the same type at different
arities (e.g. `bindConstructor<Vector3>("()")` for a no-arg version) —
resolution is by argument count, so don't register two constructors of
the same type with the same arity.

### `Class::bindField<T>(name, &T::field)`

```cpp
Class::bindField<Vector3>("X", &Vector3::x);
```

A **real pointer-to-data-member**. Reachable from `v.x` (read) and
`v.x = 5.0` (write) in GScript — both compile to the same `LdFld`/
`StFld` instructions a plain GScript field would, so bound fields are
indistinguishable from GScript-declared fields at the call site.

### `Class::bindMethod<T>(dec_Method(name, signature), &T::method)`

```cpp
Class::bindMethod<Vector3>(dec_Method("Length", "()->float"), &Vector3::length);
```

Works for both `const` and non-`const` member function pointers
(there are two overloads). `signature` is documentation/metadata only.
Reachable from `v.Length()` in GScript, dispatched the same way a
virtual call on a GScript object is (`CallVirtual`) — if no compiled
GScript override exists for that method name on the object's class
chain, RegInterp falls back to checking the native-method registry
before giving up.

Return type can be `void`, a primitive, or another bound type (the
return value marshaling is automatic either way — see "Marshaling"
below).

### `Class::bindOperator<T>(Operator::Xxx, &T::operatorXxx)`

```cpp
Class::bindOperator<Vector3>(Operator::Add, &Vector3::operator+);
Class::bindOperator<Vector3>(Operator::Equal, &Vector3::operator==);
```

`Operator` covers `Add, Sub, Multiply, Divide, Modulo, Equal, NotEqual,
Less, LessEqual, Greater, GreaterEqual`. Reachable from the
corresponding GScript operator (`a + b`, `a == b`, ...) — arithmetic
and comparison in `RegInterp` check "is either operand a bound native
instance?" *before* falling back to numeric/string semantics, so
`a + b` on two `Vector3`s calls your `operator+`, while `a + b` on two
`int`s is untouched, ordinary integer addition.

### `Class::bindProperty<T, PropType>(name, &T::getter, &T::setter)`

```cpp
Class::bindProperty<Node3D, Vector3>("Position", &Node3D::getPosition, &Node3D::setPosition);
Class::bindProperty<Node3D, bool>("Visible", &Node3D::isVisible, &Node3D::setVisible);
```

Registers two native methods under the names `get_<name>` and
`set_<name>` — the same naming convention GScript's own auto-properties
use internally (see `gs_regirgen.h`'s `compileProperty`). The setter
overload is selected automatically based on whether your setter takes
`const PropType&` or `PropType` by value. Omit the setter argument (or
pass `nullptr`) for a read-only property.

**Current call-site syntax:** `hero.get_position()` / `hero.set_position(v)`
as ordinary method calls — verified working. Direct `hero.position = v`
assignment sugar for a *bound native* property is not yet wired into
`compileAssign`'s field-writeback path (which only knows about plain
`StFld`, not "is there a registered setter for this name?"); this is a
flagged follow-up, not a silent gap — plain-GScript auto-properties
(`public int Foo { get; set; }`) are unaffected and already use
assignment syntax correctly, since those compile through a different,
already-property-aware path.

### `Class::bindConstant<T>(name, value)`

```cpp
Class::bindConstant<Vector3>("Zero", Vector3(0, 0, 0));
```

Reachable from `Vector3::Zero` in GScript (note: `::`, not `.` — bare
top-level namespaced access always compiles as a namespaced call in
this phase's codegen, the same path `Math::Pow` and `System::Println`
use). The value is materialized fresh (wrapped into a new `StructObj`)
on each access.

### `Class::bindEnum<E>(name, {{memberName, E::Value}, ...})`

```cpp
Class::bindEnum<Collider>("Collider", {
    {"Sphere", Collider::Sphere}, {"Box", Collider::Box}, {"Capsule", Collider::Capsule},
});
```

Reachable from `Collider::Sphere` etc. Enum members marshal as **plain
integers** (`Value::fromInt`), not wrapped native objects — this
matters if you also use the enum as a bound property/field/parameter
type elsewhere (e.g. `bindProperty<Node3D, Collider>("Collider", ...)`):
`marshalToValue`/`marshalFromValue` special-case any `std::is_enum_v<T>`
to route through plain-integer marshaling too, so a `Collider` read via
`hero.get_collider()` and a `Collider` read via `Collider::Sphere` are
the *same* representation (a GScript `int`), not two incompatible ones.

### `Class::wrapNativeRef<T>(obj)` — engine-owned objects (`StorageType::Native`)

Every binding above assumes the VM owns the C++ object: `bindConstructor`
heap-allocates it into a `shared_ptr` the moment GScript calls `new`, and
`wrapNative<T>` (used internally, and directly if you're handing back a
by-value result from your own C++ code) does the same. That's the wrong
model for a game engine embedding this VM the way Unity embeds Mono:
entities/components/scene nodes are allocated, pooled, and destroyed by
the engine's own systems on the engine's own schedule — the VM must
never `delete` one just because a script-side handle to it went out of
scope.

`wrapNativeRef<T>` wraps a **raw, non-owning pointer** instead:

```cpp
// EngineEntity is allocated/freed entirely by the engine — no shared_ptr,
// no VM involvement in its lifetime.
EngineEntity* e = engine.spawnEntity("Goblin");

Class::bindClass<EngineEntity>("EngineEntity");
Class::bindField<EngineEntity>("Hp", &EngineEntity::hp);
Class::bindMethod(dec_Method("TakeDamage", "(int)->int"), &EngineEntity::takeDamage);
// no bindConstructor — script can't `new` one; it only ever receives
// references the engine handed it (as a native-method return value, a
// callback argument, a global binding, ...)

Value handle = wrapNativeRef<EngineEntity>(vm.gc(), "EngineEntity", e);
```

`handle` behaves identically to a `wrapNative`-produced value at every
GScript call site — `e.hp`, `e.takeDamage(30)`, passing it as a method
argument — because `StructObj::hasNativePayload()` is what every
dispatch path (`LdFld`/`StFld`/`CallVirtual`/operators) actually checks,
and it's true for both storage kinds. The only difference is what
happens when the *wrapper* becomes unreachable and the GC collects it:
for a `wrapNative` object the GC drops the last `shared_ptr` reference
and the C++ destructor runs; for a `wrapNativeRef` object nothing
happens to the pointee at all — only the `StructObj` wrapper itself is
freed. If the engine destroys the object while a script-side handle is
still live, that handle is a dangling reference on the next call through
it — the same contract as any raw pointer crossing a C++ FFI boundary,
and the tradeoff you're accepting in exchange for the engine keeping
full control over the object's lifetime.

`unwrapNative<T>` (what every generated method/field handler calls
under the hood) reads `StructObj::storage` and transparently pulls the
pointer from `nativePayload.get()` or `nativeRef` accordingly — code you
write inside a bound method never needs to know or care which kind of
handle it was called through.

**When to use which:**
- `wrapNative` / `bindConstructor` — GScript owns the object's lifetime
  (VM-side helper structs, value-like data you construct from script).
- `wrapNativeRef` — the engine owns the object's lifetime and is just
  lending script code a handle to call through (entities, components,
  anything already living in the engine's own pools/scene graph).

### Method/property return-type semantics

What a bound method's C++ return type becomes in GScript, exactly:

| C++ return | GScript value | Notes |
|---|---|---|
| `T` (by value) | a new, independently-owned object | Copy-constructed via `marshalToValue`. Always safe, but a real copy — for a large/hot-path type, prefer returning by reference if you can. |
| `T&` (same `T` the method belongs to) | the **same** object the method was called on | Only when the method genuinely returned `*this` (checked by address, so this can never misfire on a reference to something else). This is what makes fluent/builder chaining (`view.setX(1).setY(2)`) actually work — see the bug this fixed, below. |
| `const T&` | same as `T&` | Read-only is a documentation-level convention here, not enforced by the VM — GScript itself has no `const`/readonly concept at the value level. |
| `T*` | a `StorageType::Native` reference, or `null` | Never a copy — a raw pointer return doesn't imply ownership transfer in idiomatic C++ (that's what `unique_ptr`/`shared_ptr` are for). `nullptr` → `Value::null_v()`. If the pointer is genuinely `this`, aliases back to the original Value exactly like the `T&` case. |
| `const T*` | same as `T*` | Same read-only caveat as `const T&`. |
| `void` | `null`/unit | |

Two real bugs lived here until this was actually tested end-to-end with a
fluent-builder-shaped class: `T&`/`const T&` returns were unconditionally
copied (breaking any chaining API and silently slicing polymorphic
types), and `T*`/`const T*` returns crashed outright (marshaling tried to
treat the pointer type itself as a class needing `Class::bindClass`
registration). Both are fixed in `invokeMethod`/`invokeConstMethod` — see
`CHANGES_this_session.md` for the full trace of how each was found.

## Marshaling

`marshalToValue<T>`/`marshalFromValue<T>` (used internally by every
`bind*` call above) dispatch three ways:

1. **Primitive** (`int`, `int64_t`, `float`, `double`, `bool`, `string`,
   or the escape-hatch `Value` itself) — via `GSMarshal<T>`.
2. **Enum type** — plain integer, see above.
3. **Anything else** — assumed to be another bound class/struct;
   wrapped/unwrapped via `wrapNative<T>`/`unwrapNative<T>`
   (`StructObj::nativePayload`, `StorageType::VM` — an owning copy).
   Use `wrapNativeRef<T>` directly (bypassing `marshalToValue`) if you
   need to hand back a non-owning reference instead — see
   `wrapNativeRef<T>` above.

Add a `GSMarshal<T>` specialization if you need a new primitive C++
type in a bound signature that isn't one of the seven above.

## Known limitations (flagged, not hidden)

- Bound "structs" don't yet get copy-on-assign value semantics at
  GScript call sites (see `bindStruct` above) — pending GScript's own
  struct codegen.
- Bound-property assignment sugar (`obj.prop = value`) isn't wired yet;
  use the `get_prop()`/`set_prop(value)` method-call form (see
  `bindProperty` above).
- Method overloading by parameter type isn't supported — only by
  constructor arity. Binding two methods of the same name on the same
  type will make the second registration win (last write wins in the
  registry).
- No exception-safety story yet for a native method throwing a C++
  exception mid-call — it currently propagates as an uncaught
  `std::exception` out of `RegInterp::exec`, matching how any other
  internal `runtime_error` in this phase is handled (there's no GScript
  `try`/`catch` codegen yet either — see `gs_regirgen.h`'s deferred list).
