# GScript standard library additions

This adds two new language features and a small standard library built
on top of them.

## New language features

### 1. `static { ... }` class initializer blocks

Runs arbitrary GScript statements exactly once, lazily, the first time
a class is used — either via a static method call or via `new
ClassName(...)`. Not run when the file is merely parsed/compiled.

```gscript
class Test {
    static {
        System::Println("Test initialized");
    }
    public static void hello() { System::Println("Hello"); }
}
```

See `DemoStaticInit.gs`. Main real-world use: automatically loading a
native plugin (`System::load(...)`) the first time a native-backed
class is actually used — see `io/File.gs`.

### 2. Indexer operator overloading — `operator[]` / `operator[]=`

Lets a class support `obj[key] = value` / `value = obj[key]` syntax,
same as a built-in array, with any key type and custom get/set logic:

```gscript
public V operator[](K key) { ... }        // get
public void operator[]=(K key, V value) { ... }  // set
```

See `DemoIndexer.gs`. This is what makes `lang/Dictionary.gs`'s
`dict["key"] = value` syntax work.

## Libraries

| Namespace / class    | File                        | Notes |
|-----------------------|------------------------------|-------|
| `lang.List<T>`         | `lang/List.gs`               | Growable array. `add/get/set/insertAt/removeAt/contains/indexOf/size`, plus `list[i]` indexer. |
| `lang.Dictionary<K,V>` | `lang/Dictionary.gs`         | Key/value map. `put/get/getOrDefault/containsKey/remove/size`, plus `dict[key]` indexer. O(n) lookup (simple array-backed, no native hashing). |
| `lang.StringBuilder`   | `lang/StringBuilder.gs`      | Accumulates string pieces, joins once in `toString()` — avoids O(n²) cost of repeated `s = s + part;`. Uses `lang.List` internally. |
| `io.File`              | `io/File.gs` + `io/io_native_plugin.cpp` | Real file I/O (open/read/write/close/readLine/readAll/exists), backed by a native plugin loaded automatically via a `static { System::load("io"); }` block. |

`Math::sqrt/floor/ceil/abs/pow` etc. are already built into the VM
(`System`'s `Math::` namespace) — no library needed for those.

## Building

```sh
# Core toolchain (from the project root)
make clean && make all

# Recompile any precompiled module you use — the bytecode format
# changed this session (new class-table field for static init), so an
# old .gsrc module file will fail to load with a cryptic error until
# it's rebuilt with the new gsc:
./gsc modules_src/System/String.gs -o /module/System/String.gsrc

# Build the io.File native plugin (needed only for DemoFile.gs / any
# program using io.File):
g++ -std=c++17 -O2 -Isrc -shared -fPIC -o libio.so libs_src/io/io_native_plugin.cpp
# libio.so must be reachable from gsvm's working directory when you run
# a program that uses io.File — see gs_reginterp.h's loadNativePlugin
# for the exact search order (./libio.so, libio.so, or a literal path).
```

## Running a demo

Demos live in `libs_demos/`, which also contains its own copies of the
library `.gs` files (so `--project-root libs_demos` resolves every
`import lang;` / `import io;` correctly without needing them
anywhere else):

```sh
cd libs_demos
../gsc DemoDictionary.gs -o /tmp/demo.gsrc --project-root .
../gsvm /tmp/demo.gsrc --project-root .
```

For `DemoFile.gs`, `libio.so` also needs to be in the current
directory (or wherever you run `gsvm` from) — see the build step above.

## Using these libraries in your own project

Copy `lang/` and/or `io/` (whichever you need) into your own project's
root (the directory you pass as `--project-root`, or the directory
containing your entry `.gs` file if you don't pass that flag — see
`gsc --help`/`gsvm --help`), then `import lang;` /
`import io;` as needed (a package import loads every compiled class in that folder). `lang.StringBuilder` itself depends on
`lang.List`, so bring both if you want `StringBuilder`.
