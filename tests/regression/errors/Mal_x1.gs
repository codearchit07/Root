// expect-error: GS0010
import System;
public class Mal_x1 {
    public static fn Main() {
        String s = "\x1";
        print(s);
    }
}
