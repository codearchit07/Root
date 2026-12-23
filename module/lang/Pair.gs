// lang/Pair.gs — two values kept together.
package lang;

public class Pair<A, B> {
    public A First;
    public B Second;
    public Pair(A first, B second) {
        First = first;
        Second = second;
    }
}
