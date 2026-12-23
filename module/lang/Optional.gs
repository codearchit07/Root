// lang/Optional.gs — a value that may be absent. new Optional<int>() is empty; new Optional<int>(5) holds 5.
package lang;


public class Optional<T> {
    private T value;
    private bool present;
    public Optional() { this.present = false; }
    public Optional(T v) {
        this.value = v;
        this.present = true;
    }
    public fn HasValue() -> bool { return this.present; }
    public fn Get() -> T {
        if (!this.present) panic("Optional has no value");
        return this.value;
    }
    public fn OrElse(T fallback) -> T {
        if (this.present) return this.value;
        return fallback;
    }
}
