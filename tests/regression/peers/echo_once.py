import socket
s=socket.socket(); s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1); s.bind(("127.0.0.1",9101)); s.listen(1); s.settimeout(20)
c,_=s.accept(); c.settimeout(5); d=c.recv(100); c.sendall(b"echo:"+d+b"\nsecond\n"); c.close(); s.close()
