import socket

client = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
client.connect(('localhost', 5002))


client.sendall(b'hello,echo server!')
data = client.recv(1024)
print(f"received from server: {data.decode()}")
client.close()
