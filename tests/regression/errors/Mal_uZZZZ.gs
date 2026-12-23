// expect-error: GS0010
import System;
public class Mal_uZZZZ {
    public static fn Main() {
        String s = "\uZZZZ";
        print(s);
    }
}
