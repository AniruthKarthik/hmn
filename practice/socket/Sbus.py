import socket

server=socket.socket(socket.AF_INET,socket.SOCK_STREAM )
server.bind(('localhost',4001))
server.listen()


seats=10
db=[]

while True:
    conn,addr=server.accept()
    reginfo=conn.recv(1024).decode().split(',')
    name=reginfo[0]

    conn.sendall(f"registration successful.\n total available seats{seats}".encode())

    reqticks=int(conn.recv(1024).decode())
    if reqticks<=seats:
        seats-=reqticks
        db.append((name,reqticks))
        conn.sendall(f"booked successfully\n available seats: {seats}".encode())
    else:
        conn.sendall(f"no avaible seats".encode())

    print("server db")
    for i in db: print (f"name: {i[0]} tickets: {i[1]}")
    conn.close()
