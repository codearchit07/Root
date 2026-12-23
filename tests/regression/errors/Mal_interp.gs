// expect-error: GS0010
import System;
public class Mal_interp {
    public static fn Main() {
        String s = $"a\xZ{1}";
        print(s);
    }
}
