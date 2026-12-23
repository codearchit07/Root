// peer: echo_once.py
import System;
import lang;
import net;
public class SocketClient {
    static fn Talk(Socket s) {
        match s.Send("hello") {
            Ok(n) => print(s.ReadLine()),
            Err(e) => print("send failed " + e),
        }
        print(s.ReadLine());
        s.Close();
    }
    public static fn Main() {
        match Socket.CreateConnection("127.0.0.1", 9101) {
            Ok(s) => Talk(s),
            Err(e) => print("connect failed " + e),
        }
        match Socket.CreateConnection("127.0.0.1", 9) {
            Ok(t) => print("unexpected"),
            Err(e) => print("refused ok"),
        }
    }
}
