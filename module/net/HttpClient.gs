// net/HttpClient.gs — minimal HTTP/1.0 client over net/Socket (plain http only, no TLS).
//   HttpResponse r = HttpClient.Get("http://example.com/");
//   print(r.Status + " " + r.Body);
package net;
import lang;


public class HttpResponse {
    public int Status = 0;
    public String StatusText = "";
    public String Headers = "";     // raw header block, "Name: value" lines
    public String Body = "";

    // Case-insensitive header lookup; "" when absent.
    public fn Header(String name) -> String {
        String want = name.ToLower();
        String[] lines = this.Headers.Split("\n");
        for (int i = 0; i < lines.Length; i++) {
            String line = lines[i];
            int c = line.IndexOf(":");
            if (c > 0 && line.substringRange(0, c).ToLower() == want) return line.Substring(c + 1).Trim();
        }
        return "";
    }
}

public class HttpClient {
    public static fn Get(String url) -> Result<HttpResponse, String> {
        return HttpClient.Request("GET", url, "", "");
    }
    public static fn Post(String url, String body, String contentType) -> Result<HttpResponse, String> {
        return HttpClient.Request("POST", url, body, contentType);
    }

    public static fn Request(String method, String url, String body, String contentType) -> Result<HttpResponse, String> {
        Url u = Url.Parse(url);
        if (u.Scheme == "https") return Err("https is not supported (no TLS)");
        return match Socket.CreateConnection(u.Host, u.Port) {
            Ok(s) => HttpClient.Exchange(s, u, method, body, contentType),
            Err(e) => Err(e),
        };
    }

    private static fn Exchange(Socket s, Url u, String method, String body, String contentType) -> Result<HttpResponse, String> {
        String req = method + " " + u.PathAndQuery() + " HTTP/1.0\r\nHost: " + u.Host + "\r\nConnection: close\r\nUser-Agent: gs-http/1\r\n";
        if (body.Length() > 0) {
            req = req + "Content-Type: " + contentType + "\r\nContent-Length: " + str(body.Length()) + "\r\n";
        }
        req = req + "\r\n" + body;
        match s.SendAll(req) {
            Ok(_) => {},
            Err(e) => { s.Close(); return Err(e); }
        }
        String all = "";
        while (true) {
            String chunk = s.Recv(4096);
            if (chunk.Length() == 0) break;
            all = all + chunk;
        }
        s.Close();
        int split = all.IndexOf("\r\n\r\n");
        if (split < 0) return Err("malformed response");
        String head = all.substringRange(0, split);
        HttpResponse r = new HttpResponse();
        r.Body = all.Substring(split + 4);
        int eol = head.IndexOf("\r\n");
        String status = head;
        if (eol >= 0) {
            status = head.substringRange(0, eol);
            r.Headers = head.Substring(eol + 2).Replace("\r", "");
        }
        String[] parts = status.Split(" ");
        if (parts.Length < 2) return Err("bad status line: " + status);
        r.Status = parts[1].ToInt();
        r.StatusText = status.Substring(status.IndexOf(parts[1]) + parts[1].Length()).Trim();
        return Ok(r);
    }
}
