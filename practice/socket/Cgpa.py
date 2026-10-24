import socket

client = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
client.connect(('localhost', 4000))

marks = "10, 10, 10, 10, 860"
client.sendall(marks.encode())
print(client.recv(1024).decode())
