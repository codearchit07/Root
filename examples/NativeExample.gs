
// ════════════════════════════════════════════════════════════════════
// NativeExample.gs — GScript v10 Native Interface Demo
//
// Shows how GScript declares and calls C++ native functions.
//
// Build the plugin first:
//   g++ -std=c++17 -shared -fPIC -o libmyplugin.so native_plugin.cpp
//
// Run:
//   ./gsvm NativeExample.gs
// ════════════════════════════════════════════════════════════════════

import lang;

// ── Native static class declarations ─────────────────────────────────
// The 'native' keyword on methods tells the compiler these are
// implemented in C++ and will be resolved after System.load().

class NativeMath {
    public static native fn MultiplyAdd(int a, int b, int c) -> int;
    public static native fn Hypot(double x, double y) -> double;
    public static native fn Repeat(string s, int n) -> string;
    public static native fn Clamp(double v, double lo, double hi) -> double;
    public static native fn IsPrime(int n) -> bool;
    public static native fn Factorial(int n) -> Result<long, String>;
}

class StringUtils {
    public static native fn ToUpper(string s) -> string;
    public static native fn ToLower(string s) -> string;
    public static native fn Reverse(string s) -> string;
    public static native fn IndexOf(string haystack, string needle) -> int;
    public static native fn StartsWith(string s, string prefix) -> bool;
}

class ArrayUtils {
    public static native fn Sum(double[] arr) -> double;
    public static native fn Average(double[] arr) -> Result<double, String>;
    public static native fn Max(double[] arr) -> Result<double, String>;
    public static native fn SortAsc(double[] arr) -> double[];
}

class NativeFactory {
    public static native fn MakePlayer(string name, int hp) -> Player;
    public static native fn SerializePlayer(Player p) -> string;
}

// ── Native instance class ─────────────────────────────────────────────
// NativeCounter has its methods implemented in C++, but is a
// normal GScript class from the caller's perspective.
class NativeCounter {
    // Backing field (managed by native code via field_get/set)
    int _count = 0;

    public NativeCounter() {}

    public native fn Increment();
    public native fn Decrement();
    public native fn Value() -> int;
    public native fn Reset();
}

// ── Player class (used by NativeFactory.makePlayer) ─────────────────
class Player {
    string playerName;
    int    Hp;
    long   score;

    Player(string playerName, int hp, long score) {
        this.playerName = playerName;
        this.Hp         = hp;
        this.score      = score;
    }

    override fn ToString() -> string {
        return "Player{" + this.playerName
             + " hp=" + this.Hp
             + " score=" + this.score + "}";
    }

    fn TakeDamage(int dmg) {
        this.Hp -= dmg;
        if (this.Hp < 0) this.Hp = 0;
    }
}

// ════════════════════════════════════════════════════════════════════
// DEMO FUNCTIONS
// ════════════════════════════════════════════════════════════════════

static class NativeDemos {
    fn DemoNativeMath() {
        print("── NativeMath ─────────────────────");

        int r1 = NativeMath.MultiplyAdd(3, 4, 5);
        print("multiplyAdd(3,4,5)   = " + r1);    // 17

        double r2 = NativeMath.Hypot(3.0, 4.0);
        print("hypot(3,4)           = " + r2);    // 5.0

        string r3 = NativeMath.Repeat("abc", 3);
        print("repeat(abc,3)        = " + r3);    // abcabcabc

        double r4 = NativeMath.Clamp(1.5, 0.0, 1.0);
        print("clamp(1.5, 0, 1)     = " + r4);   // 1.0

        double r5 = NativeMath.Clamp(-0.5, 0.0, 1.0);
        print("clamp(-0.5, 0, 1)    = " + r5);   // 0.0

        bool prime1 = NativeMath.IsPrime(97);
        bool prime2 = NativeMath.IsPrime(100);
        print("isPrime(97)          = " + prime1);  // true
        print("isPrime(100)         = " + prime2);  // false

        match NativeMath.Factorial(12) {
            Ok(fact) => print("factorial(12)        = " + fact),   // 479001600
            Err(e) => print("factorial failed: " + e),
        }
        match NativeMath.Factorial(-1) {
            Ok(fact) => print("unexpected"),
            Err(e) => print("factorial(-1)        : " + e),     // an error value, not an exception
        }
    }

    fn DemoNativeStrings() {
        print("── StringUtils ────────────────────");

        string upper = StringUtils.ToUpper("hello world");
        print("toUpper(hello world) = " + upper);   // HELLO WORLD

        string lower = StringUtils.ToLower("GSCRIPT");
        print("toLower(GSCRIPT)     = " + lower);   // gscript

        string rev = StringUtils.Reverse("racecar");
        print("reverse(racecar)     = " + rev);     // racecar

        int idx = StringUtils.IndexOf("hello world", "world");
        print("indexOf(world)       = " + idx);     // 6

        int idx2 = StringUtils.IndexOf("hello world", "xyz");
        print("indexOf(xyz)         = " + idx2);    // -1

        bool sw = StringUtils.StartsWith("GScript v10", "GScript");
        print("startsWith(GScript)  = " + sw);      // true
    }

    fn DemoNativeArrays() {
        print("── ArrayUtils ─────────────────────");

        double[] data = [5.0, 3.0, 8.0, 1.0, 9.0, 2.0, 7.0, 4.0, 6.0];

        double s = ArrayUtils.Sum(data);
        print("sum      = " + s);       // 45.0

        match ArrayUtils.Average(data) {
            Ok(avg) => print("average  = " + avg),     // 5.0
            Err(e) => print("average failed: " + e),
        }
        match ArrayUtils.Max(data) {
            Ok(mx) => print("max      = " + mx),      // 9.0
            Err(e) => print("max failed: " + e),
        }

        double[] sorted = ArrayUtils.SortAsc(data);
        print("sorted   = ", end: "");
        for (double v in sorted) print(v + " ", end: "");
        print("");                       // 1 2 3 4 5 6 7 8 9

        // Pass a dynamically-sized array
        int n = 6;
        double[] buf = new double[n];
        for (int i = 0; i < n; i++) buf[i] = (double)(i + 1);
        print("sum(1..6) = " + ArrayUtils.Sum(buf));  // 21.0
    }

    fn DemoNativeObjects() {
        print("── NativeFactory & Object interop ─");

        // Create a GScript Player object from C++ code
        Player p = NativeFactory.MakePlayer("Bob", 150);
        print(p.ToString());

        // Use it from GScript
        p.TakeDamage(50);
        print("after damage: " + p.ToString());

        // Pass GScript object to C++ for serialization
        string serial = NativeFactory.SerializePlayer(p);
        print("serialized: " + serial);
    }

    fn DemoNativeCounter() {
        print("── NativeCounter (instance methods) ─");

        NativeCounter counter = new NativeCounter();
        print("initial: " + counter.Value());  // 0

        counter.Increment();
        counter.Increment();
        counter.Increment();
        print("after 3x increment: " + counter.Value());  // 3

        counter.Decrement();
        print("after decrement: " + counter.Value());     // 2

        counter.Reset();
        print("after reset: " + counter.Value());         // 0

        // Multiple independent counters
        NativeCounter c1 = new NativeCounter();
        NativeCounter c2 = new NativeCounter();
        for (int i = 0; i < 5; i++) c1.Increment();
        for (int i = 0; i < 3; i++) c2.Increment();
        print("c1=" + c1.Value() + " c2=" + c2.Value());  // c1=5 c2=3
    }
}

// ════════════════════════════════════════════════════════════════════
// ENTRY POINT
// ════════════════════════════════════════════════════════════════════

fn main() {
    print("native interface demo");
    // load the native plugin (libmyplugin.so); the VM calls gs_lib_init(ctx, env) right after dlopen()
    System.load("myplugin");
    NativeDemos.DemoNativeMath();
    NativeDemos.DemoNativeStrings();
    NativeDemos.DemoNativeArrays();
    NativeDemos.DemoNativeObjects();
    NativeDemos.DemoNativeCounter();
    print("native interface demo complete");
}
