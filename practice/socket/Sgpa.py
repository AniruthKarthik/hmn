import socket

server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
server.bind(('localhost', 4000))
server.listen(1)
conn, addr = server.accept()

data = conn.recv(1024).decode()
marks = [int(m) for m in data.split(',')]
tot = sum(marks)
gpa = (tot/500)*10

res = f"total: {tot},gpa: {gpa}"
conn.sendall(res.encode())
