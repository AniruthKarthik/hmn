import socket

client=socket.socket(socket.AF_INET,socket.SOCK_STREAM)
client.connect(('localhost',4001))

reginfo=input("enter registration info as name,email")
client.sendall(reginfo.encode())

cat=client.recv(1024).decode()
print(cat)

order=input("enter order as prod qty")
client.sendall(order.encode())

bill=client.recv(1024).decode()
print(bill)

client.close()
