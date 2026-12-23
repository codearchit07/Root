// expect-error: GS0010
import System;
public class Mal_charx {
    public static fn Main() {
        String s = '\x';
        print(s);
    }
}
