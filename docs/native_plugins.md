# Native plug-ins

Declare in G#, implement in C++, register by name. Working example: `examples/native/` (`sh examples/native/run.sh`).

```
public static native fn Scale(int[] values, int k);                 // G#
static void Scale(gs::array<int32_t> a, int32_t k) { ... }          // C++
GS_PLUGIN { reg.add<&Scale>("Native.Scale"); }
```

`System.load("path/lib.so")` returns `Result<bool, String>` (needs `import lang;`).

| G# | C++ | how it is passed |
|---|---|---|
| int, long, uint, ulong, short, byte, bool, char, float, double | int32_t, int64_t, ..., bool, char16_t | value |
| `mut &int` etc. | `int32_t&` | reference to the G# cell |
| String | `gs::str` | view, no copy |
| number/bool/char array | `gs::array<T>` | view; use `[]` (elements are not contiguous) |
| class object, or an instance native's `this` | `gs::object` | view; `get<T>(i)` in declaration order, base class first |
| `-> Result<T, String>` | `gsnative::Result<T>` | wrapper built by the compiler |

* A native may return a primitive or a String (a returned String is copied into G#). To return data, fill a `mut &` or array argument.
* The signature is checked at the first call. Field types behind `gs::object::get` are not checked.
* Do not keep any view after the call returns. A C++ exception must not leave a native.
* Not supported: String or object arrays, objects as return values, callbacks. Linux/macOS (`dlopen`).
