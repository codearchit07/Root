import System;
public struct Pt { public int x; public double y; public bool b; };
public class SizeofTest {
    public static fn Main() {
        print(sizeof(int));
        print(sizeof(char));
        print(sizeof(Pt));
        print(sizeof(String));
    }
}
