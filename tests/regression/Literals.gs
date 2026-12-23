import System;
import lang;
public class Person { public int Age; public String Name; public Person() = default; }
public struct Pt { public int x; public double y; public bool b; };
class Literals {
    static int n = 0;
    static fn Next() -> int { n = n + 1; return n; }
    static fn Pair(int a, int b) -> String { return a + "," + b; }
    public static fn Main() {
        Dictionary<String, int> d = {"a": 1, "b": 2};
        print(d.Get("b"));
        Tuple t = (10, "x");
        print(t[1]);
        Person p = new Person{Name: "Ann", Age: 3};
        print(p.Name + p.Age);
        print(sizeof(int) + " " + sizeof(char) + " " + sizeof(Pt) + " " + sizeof(String));
        cstring c = "héllo";
        print(c.Length());
        print(Pair(Next(), Next()));
    }
}
