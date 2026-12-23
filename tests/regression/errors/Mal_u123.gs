// expect-error: GS0010
import System;
public class Mal_u123 {
    public static fn Main() {
        String s = "\u123";
        print(s);
    }
}
