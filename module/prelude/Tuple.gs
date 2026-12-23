// prelude/Tuple.gs: the class behind `(A, B, ..)`; one copy is made for each length a program uses.
public class Tuple<T...> {
    public readonly T... Item;
    public Tuple(T... a) { this.Item... = a...; }
    public fn At...() -> T { return this.Item...; }
    public fn Size() -> int { return sizeof...(T); }
}
