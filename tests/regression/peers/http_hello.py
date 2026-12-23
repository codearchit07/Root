import http.server
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        b=b"hi there"; self.send_response(200); self.send_header("Content-Type","text/plain"); self.send_header("Content-Length",str(len(b))); self.end_headers(); self.wfile.write(b)
    def log_message(self,*a): pass
s=http.server.HTTPServer(("127.0.0.1",9103),H); s.timeout=20; s.handle_request()
