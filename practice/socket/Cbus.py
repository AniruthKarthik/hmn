import socket

client=socket.socket(socket.AF_INET,socket.SOCK_STREAM)
client.connect(('localhost',4001))

client.sendall(b"A,a@abc.com")
print(client.recv(1024).decode())

client.sendall(b"2")
print(client.recv(1024).decode())
