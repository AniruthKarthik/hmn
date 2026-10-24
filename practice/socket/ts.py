import socket
import threading


def handleC(conn, adr):
    while True:
        data = conn.recv(1024)
        if not data:
            break
        conn.sendall(data)
    conn.close()


server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
server.bind(('localhost', 5002))
server.listen(5)

while True:
    conn, adr = server.accept()
    threading.Thread(target=handleC, args=(conn, adr)).start()
