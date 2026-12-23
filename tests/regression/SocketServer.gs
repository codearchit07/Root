// peer: client_ping.py
import System;
import lang;
import net;
public class SocketServer {
    static fn Serve(Socket srv) {
        print("listening");
        match srv.Accept() {
            Ok(c) => Answer(c),
            Err(e) => print("accept failed " + e),
        }
        srv.Close();
    }
    static fn Answer(Socket c) {
        print(c.ReadLine());
        match c.SendLine("pong") {
            Ok(_) => {},
            Err(e) => print("send failed " + e),
        }
        c.Close();
    }
    public static fn Main() {
        match Socket.CreateServer("127.0.0.1", 9102) {
            Ok(srv) => Serve(srv),
            Err(e) => print("listen failed " + e),
        }
    }
}
