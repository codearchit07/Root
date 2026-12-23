// expect-error: GS0001
import System;
public class Mal_unterminated {
    public static fn Main() {
        String s = "abc\;
        print(s);
    }
}
