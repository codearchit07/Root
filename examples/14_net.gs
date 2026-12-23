// 14_net: a TCP server and client talking in one program (net.Socket); every step returns a Result.
import lang;
import net;

fn talk(Socket server, Socket client) {
    match server.Accept() {
        Ok(conn) => exchange(conn, client),
        Err(e) => print("accept failed:", e),
    }
}

fn exchange(Socket conn, Socket client) {
    match client.SendLine("hello server") {
        Ok(_) => print("server got:", conn.ReadLine()),
        Err(e) => print("send failed:", e),
    }
    match conn.SendLine("hello client") {
        Ok(_) => print("client got:", client.ReadLine()),
        Err(e) => print("send failed:", e),
    }
    client.Close(); conn.Close();
}

fn main() {
    int port = 8766;
    match Socket.CreateServer("127.0.0.1", port) {
        Ok(server) => connect(server, port),
        Err(e) => print("listen failed:", e),
    }
}

fn connect(Socket server, int port) {
    match Socket.CreateConnection("127.0.0.1", port) {
        Ok(client) => talk(server, client),
        Err(e) => print("connect failed:", e),
    }
    server.Close();
}
