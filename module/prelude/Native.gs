// prelude/Native.gs: `System.load(path)` and the error state behind natives declared `-> Result<T, String>`.
public static class NativeLib {
    public static native fn Load(String path) -> Result<bool, String>;
    public static native fn Failed() -> bool;
    public static native fn Error() -> String;
}
