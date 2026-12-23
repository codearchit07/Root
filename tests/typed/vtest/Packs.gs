// module used by tests/typed/VariadicModules: variadic templates declared in another file.
package vtest;

public class Bundle<T...> {
    public T... Item;
    public Bundle(T... a) { this.Item... = a...; }
    public fn Count() -> int { return sizeof(T); }
}

fn total<T...>(T... args) -> int { return (0 + ... + args); }
fn joined<T...>(T... args) -> String { return ("" + ... + args); }

// the module's own non-generic code calling its variadic functions
fn sumOfFour() -> int { return total(1, 2, 3, 4); }
public static class Report {
    public static fn Line() -> String { return joined("a", 1, "b"); }
}
