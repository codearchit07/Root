// lang/Debug.gs: assertions that `-DNDEBUG` removes (preprocessor).
package lang;

public static class Debug {
    public static fn Assert(bool condition, String message) {
#ifndef NDEBUG
        if (!condition) panic("assertion failed: " + message);
#endif
    }
}
