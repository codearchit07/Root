// peer: http_hello.py
import System;
import lang;
import net;
public class HttpGet {
    public static fn Main() {
        match HttpClient.Get("http://127.0.0.1:9103/hello") {
            Ok(r) => print(r.Status + " " + r.Header("Content-Type") + " [" + r.Body + "]"),
            Err(e) => print("http failed " + e),
        }
    }
}
