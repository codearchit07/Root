// expect-error: GS0010
import System;
public class Mal_xGG {
    public static fn Main() {
        String s = "\xGG";
        print(s);
    }
}
