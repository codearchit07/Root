// expect-error: GS0010
import System;
public class Mal_charu {
    public static fn Main() {
        String s = '\u12';
        print(s);
    }
}
