# Root (formerly G#)

Root is a statically typed, compiled language with C#-style classes and Rust-inspired borrowing and error handling. It is written in C++17 and runs on its own typed-register virtual machine.

> **Status: in development.** Root is being renamed from G# (GScript). The tools are still called `gsc` and `gsvm`, and source files use `.gs`.

```gs
import lang;

interface IShape { fn Area() -> int; }

class Square : IShape {
    int side;
    public Square(int side) { this.side = side; }
    public override fn Area() -> int { return side * side; }
}

fn divide(a: int, b: int) -> Result<int, String> {
    if (b == 0) return Err("division by zero");
    return Ok(a / b);
}

fn bump(mut &n: int) { n++; }

fn main() {
    List<int> nums = [1, 2, 3];
    int total = 0;
    for (int n in nums) { total += n; }
    bump(mut &total);

    IShape shape = new Square(total);
    print("total", total, "area", shape.Area());

    String result = match divide(10, 0) {
        Ok(v) => str(v),
        Err(e) => e,
    };
    print(result);
}
```

## Features

- **Static typing** with `let` inference. The VM uses type-specific opcodes and does no run-time type tests.
- **Object model:** classes, value-type structs, interfaces, abstract classes, properties, enums and overloading.
- **Compile-time generics** through monomorphization.
- **Borrowing:** parameters are read-only unless declared `mut &`, with borrow and null checks in the compiler.
- **Errors as values:** `Result<T, E>` with `match`, plus `panic` for bugs. There are no exceptions.
- **Lambdas and delegates,** with closures that capture by value.
- **Standard collections:** `List`, `Dictionary`, `Stack`, `Queue`, `HashSet` and more.
- **Native C++ plugins** loaded at run time (Linux/macOS).

## Build

You need a C++17 compiler and Make (or CMake 3.10+).

```sh
git clone https://github.com/codearchit07/Root.git
cd Root
make
```

The Makefile defaults to `g++`. To use Clang, run `make CXX=clang++`.

## Usage

Run these from the repository root so that `./module` is found.

```sh
./gsc --run examples/01_basics.gs              # compile and run
./gsc examples/01_basics.gs -o basics.gsrc     # compile to bytecode
./gsvm basics.gsrc                             # run bytecode
```

| Option | Purpose |
|---|---|
| `--module-dir <dir>` | Where to find library modules (default `./module`) |
| `--project-root <dir>` | Where project imports resolve from |
| `--disassemble` | Also write a readable bytecode listing |
| `-DNAME[=value]` | Define a preprocessor macro |

Run `./gsc --help` for the full list.

## How it works

```
.gs → parse → monomorphize → type → semantic, borrow and null checks → typed IR → .gsrc → gsvm
```

## Project layout

| Path | Contents |
|---|---|
| `src/` | Compiler, VM and native runtime |
| `module/` | Standard library, written in Root |
| `examples/` | Sample programs, including a native plugin |
| `tests/` | Typed backend and regression tests |
| `docs/` | Design notes (some describe the previous VM) |

## Tests

```sh
make test
```

At the time of writing, all 46 typed backend tests pass. The regression suite passes 64 of 76; the rest cover work still in progress, including some file, networking, serialization and inference cases.

## License

[MIT](LICENSE) © 2026 CoreArchitect
