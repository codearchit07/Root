// net/Socket.gs — TCP/UDP sockets (IPv4), implemented by the VM itself (src/gs_network.cpp).
// Nothing to load. Python-socket-flavoured API:
//   Socket s = new Socket(); s.connect("example.com", 80); s.send("GET / ...");
//   String resp = s.recv(4096); s.close();
// Server: bind / listen / accept (see examples/SocketServerExample.gs).
package net;
import lang;


public class Socket {
    // Python-`socket`-module-style constants — Socket.AF_INET,
    // Socket.SOCK_STREAM, Socket.SOCK_DGRAM (IPv4 only; see
    // net_native_plugin.cpp's file header for scope).
    public static int AF_INET     = 2;
    public static int SOCK_STREAM = 1;
    public static int SOCK_DGRAM  = 2;

    // Natives implemented by the VM itself (src/gs_network.cpp): no plugin and no System.load.
    internal static native fn NativeSocket(int family, int type) -> long;
    internal static native fn NativeConnect(long fd, String host, int port) -> bool;
    internal static native fn NativeBind(long fd, String host, int port) -> bool;
    internal static native fn NativeListen(long fd, int backlog) -> bool;
    internal static native fn NativeAccept(long fd) -> long;
    internal static native fn NativeSend(long fd, String data) -> int;
    internal static native fn NativeRecv(long fd, int bufsize) -> String;
    internal static native fn NativeSendBytes(long fd, byte[] data) -> int;
    internal static native fn NativeRecvBytes(long fd, int bufsize) -> byte[];
    internal static native fn NativeClose(long fd);
    internal static native fn NativeSetTimeoutMs(long fd, long millis);
    internal static native fn NativeSetReuseAddr(long fd, bool on);
    internal static native fn NativeGetPeerHost(long fd) -> String;
    internal static native fn NativeGetPeerPort(long fd) -> int;
    internal static native fn NativeLastError() -> String;

    private long fd;
    private bool isOpen;
    private bool isConnected;
    // Buffer for readLine() — recv() only ever returns "whatever the OS
    // handed back right now", which may contain multiple lines, a
    // partial line, or a mix of both, so readLine() needs to hold onto
    // leftovers between calls. Mirrors Python's socket.makefile()
    // giving you buffered readline() on top of raw, unbuffered recv().
    private String lineBuffer = "";

    // socket.socket() in Python defaults to (AF_INET, SOCK_STREAM);
    // this constructor mirrors that default exactly.
    // Ok(socket), or Err(message) when the OS cannot create it. socket.socket() in Python: (AF_INET, SOCK_STREAM).
    public static fn Create() -> Result<Socket, String> {
        return Socket.CreateWith(Socket.AF_INET, Socket.SOCK_STREAM);
    }

    public static fn CreateWith(int family, int type) -> Result<Socket, String> {
        long newFd = Socket.NativeSocket(family, type);
        if (newFd < 0) return Err("failed to create socket: " + Socket.NativeLastError());
        Socket s = new Socket(newFd);
        s.isConnected = false;
        return Ok(s);
    }

    // Internal only — wraps an ALREADY-CONNECTED fd (as returned by
    // accept()) without opening a new OS socket. Distinct arity (1)
    // from both public constructors (0 and 2 args) so overload
    // resolution never has to guess between them.
    private Socket(long existingFd) {
        this.fd = existingFd;
        this.isOpen = true;
        this.isConnected = true;
    }

    // ── Pythonic one-liner factories ──────────────────────────────
    // socket.create_connection((host, port)) in Python — creates AND
    // connects in a single call, the common case for a client.
    //   Socket s = Socket.createConnection("example.com", 80);
    public static fn CreateConnection(String host, int port) -> Result<Socket, String> {
        return match Socket.Create() {
            Ok(s) => Socket.Connected(s, host, port),
            Err(e) => Err(e),
        };
    }

    private static fn Connected(Socket s, String host, int port) -> Result<Socket, String> {
        return match s.Connect(host, port) {
            Ok(_) => Ok(s),
            Err(e) => Err(e),
        };
    }

    // socket.create_server((host, port)) in Python 3.8+ — creates,
    // sets SO_REUSEADDR, binds, AND listens in a single call, the
    // common case for a server. backlog defaults to 5 (Python's
    // create_server default is 128; 5 matches this project's own
    // listen() examples and is plenty for a demo/small server).
    //   Socket server = Socket.createServer("0.0.0.0", 9000);
    public static fn CreateServer(String host, int port) -> Result<Socket, String> {
        return Socket.CreateServer(host, port, 5);
    }

    public static fn CreateServer(String host, int port, int backlog) -> Result<Socket, String> {
        return match Socket.Create() {
            Ok(s) => Socket.Serving(s, host, port, backlog),
            Err(e) => Err(e),
        };
    }

    private static fn Serving(Socket s, String host, int port, int backlog) -> Result<Socket, String> {
        s.SetReuseAddr(true);
        match s.Bind(host, port) {
            Ok(_) => {},
            Err(e) => { return Err(e); }
        }
        match s.Listen(backlog) {
            Ok(_) => {},
            Err(e) => { return Err(e); }
        }
        return Ok(s);
    }


    // socket.connect((host, port)) in Python — split into two
    // arguments here since GScript has no tuple literal.
    public fn Connect(String host, int port) -> Result<bool, String> {
        bool ok = Socket.NativeConnect(this.fd, host, port);
        if (!ok) return Err("connect to " + host + ":" + str(port) + " failed: " + Socket.NativeLastError());
        this.isConnected = true;
        return Ok(true);
    }

    // socket.bind((host, port)) in Python. host "" / "0.0.0.0" means
    // "any interface" (INADDR_ANY), same as Python.
    public fn Bind(String host, int port) -> Result<bool, String> {
        bool ok = Socket.NativeBind(this.fd, host, port);
        if (!ok) return Err("bind to " + host + ":" + str(port) + " failed: " + Socket.NativeLastError());
        return Ok(true);
    }

    // socket.listen(backlog) in Python.
    public fn Listen(int backlog) -> Result<bool, String> {
        bool ok = Socket.NativeListen(this.fd, backlog);
        if (!ok) return Err("listen failed: " + Socket.NativeLastError());
        return Ok(true);
    }

    // socket.accept() in Python — returns just the new connected
    // Socket (not a (conn, addr) pair); use the returned socket's
    // getPeerHost()/getPeerPort() for the address half.
    public fn Accept() -> Result<Socket, String> {
        long clientFd = Socket.NativeAccept(this.fd);
        if (clientFd < 0) return Err("accept failed: " + Socket.NativeLastError());
        return Ok(new Socket(clientFd));
    }

    // socket.send(data) in Python (text form) — returns bytes actually sent.
    public fn Send(String data) -> Result<int, String> {
        int n = Socket.NativeSend(this.fd, data);
        if (n < 0) return Err("send failed: " + Socket.NativeLastError());
        return Ok(n);
    }

    // socket.sendall(data) in Python — loops send() until every byte
    // (by length, not just by String identity) is confirmed sent.
    public fn SendAll(String data) -> Result<bool, String> {
        int total = data.Length();
        int sent = 0;
        while (sent < total) {
            String remaining = data.substringRange(sent, total);
            int n = 0;
            match this.Send(remaining) {
                Ok(v) => { n = v; },
                Err(e) => { return Err(e); }
            }
            if (n <= 0) return Err("sendAll: connection closed before all data was sent");
            sent = sent + n;
        }
        return Ok(true);
    }

    // socket.recv(bufsize) in Python (text form) — "" means the peer
    // closed the connection (same as Python's b"" sentinel), matching
    // eof()-style conventions elsewhere in this project (see
    // io/File.gs's readLine()).
    public fn Recv(int bufsize) -> String {
        return Socket.NativeRecv(this.fd, bufsize);
    }

    // ── Buffered, line-based convenience (like Python's
    //    socket.makefile().readline()/write()) — the easiest way to
    //    speak a line-based text protocol without manually chunking
    //    recv() calls yourself. See examples/socket_lines_example.gs.

    // Sends `line` followed by "\n". (Named to match this class's
    // existing send()/sendAll() naming rather than introducing a
    // separate "write" vocabulary.)
    public fn SendLine(String line) -> Result<bool, String> {
        return this.SendAll(line + "\n");
    }

    // Reads and returns ONE line (the trailing "\n", and a preceding
    // "\r" if present, are stripped) — buffers any extra data received
    // past the newline for the NEXT readLine()/recv() call, and blocks
    // (subject to setTimeout()) reading more from the socket only when
    // the buffer doesn't already contain a complete line. Returns ""
    // once the peer has closed the connection AND the buffer is empty
    // (same "" == EOF convention as recv()).
    public fn ReadLine() -> String {
        while (true) {
            int nl = this.lineBuffer.IndexOf("\n");
            if (nl >= 0) {
                String line = this.lineBuffer.substringRange(0, nl);
                this.lineBuffer = this.lineBuffer.Substring(nl + 1);
                int lineLen = line.Length();
                if (lineLen > 0 && line.substringRange(lineLen - 1, lineLen) == "\r") {
                    line = line.substringRange(0, lineLen - 1);
                }
                return line;
            }
            String chunk = this.Recv(4096);
            if (chunk.Length() == 0) {
                // Peer closed. Flush whatever's left in the buffer (a
                // final line with no trailing newline) exactly once;
                // after that, an empty buffer means true EOF.
                if (this.lineBuffer.Length() == 0) return "";
                String rest = this.lineBuffer;
                this.lineBuffer = "";
                return rest;
            }
            this.lineBuffer = this.lineBuffer + chunk;
        }
    }

    // Binary-safe counterparts of send()/recv() — see
    // net_native_plugin.cpp's nativeSendBytes/nativeRecvBytes doc
    // comment for why these are a single bulk native call each,
    // unlike io/File.gs's byte[] helpers.
    public fn SendBytes(byte[] data) -> Result<int, String> {
        int n = Socket.NativeSendBytes(this.fd, data);
        if (n < 0) return Err("send failed: " + Socket.NativeLastError());
        return Ok(n);
    }

    public fn RecvBytes(int bufsize) -> byte[] {
        return Socket.NativeRecvBytes(this.fd, bufsize);
    }

    // socket.settimeout(seconds) in Python (seconds, possibly
    // fractional — converted to whole milliseconds for the native
    // SO_RCVTIMEO/SO_SNDTIMEO call).
    public fn SetTimeout(double seconds) {
        long millis = (long)(seconds * 1000.0);
        Socket.NativeSetTimeoutMs(this.fd, millis);
    }

    // setsockopt(SOL_SOCKET, SO_REUSEADDR, 1) in Python — commonly set
    // on a server socket right after creation, before bind(), so
    // restarting a listener doesn't fail with "address already in use".
    public fn SetReuseAddr(bool on) {
        Socket.NativeSetReuseAddr(this.fd, on);
    }

    // socket.getpeername() in Python, split into two accessors since
    // GScript has no tuple return.
    public fn GetPeerHost() -> String {
        return Socket.NativeGetPeerHost(this.fd);
    }

    public fn GetPeerPort() -> int {
        return Socket.NativeGetPeerPort(this.fd);
    }

    public fn Connected() -> bool {
        return this.isConnected;
    }

    // socket.close() in Python.
    public fn Close() {
        if (!this.isOpen) return;
        Socket.NativeClose(this.fd);
        this.isOpen = false;
        this.isConnected = false;
    }
}
