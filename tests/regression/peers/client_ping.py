import socket,time
time.sleep(1.5)
s=socket.create_connection(("127.0.0.1",9102),timeout=5)
s.sendall(b"ping\n"); s.recv(100); s.close()
