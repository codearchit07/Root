import System;
import net;
import lang;
public class LibsUrlBase64Strings {
    public static fn Main() {
        Url u = Url.Parse("http://127.0.0.1:9103/a/b?x=1&y=2#frag");
        print(u.Host + " " + u.Port + " " + u.Path + " " + u.Query + " " + u.Fragment);
        print(Url.Encode("a b&c/é") + " " + Url.Decode("a%20b+c"));
        print(Base64.EncodeString("Hello, G#!") + " " + Base64.EncodeString("ab"));
        match Base64.Decode("SGVsbG8sIEcjIQ==") {
            Ok(d) => print(d.Length + " " + d[0] + " " + d[7]),
            Err(e) => print("error " + e),
        }
        String[] parts = new String[3]; parts[0] = "a"; parts[1] = "b"; parts[2] = "c";
        print(Strings.Join(parts, "-") + " " + Strings.Between("x[abc]y", "[", "]") + " " + Strings.IsDigits("123"));
    }
}
