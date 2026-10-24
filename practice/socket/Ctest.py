import socket
import threading
import os

# --- PHASE 1: TCP QUIZ ---
tcp_client = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
tcp_client.connect(('localhost', 4000))

# Prompt for name and SAVE it locally in 'my_name'
prompt = tcp_client.recv(1024).decode()
my_name = input(prompt)
tcp_client.sendall(my_name.encode())

# Answer the 3 Questions
for _ in range(3):
    msg = tcp_client.recv(1024).decode()
    ans = input(msg)
    tcp_client.sendall(ans.encode())

print(tcp_client.recv(1024).decode())
tcp_client.close()


# --- PHASE 2: UDP FILE TRANSFER ---
udp_client = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
server_addr = ('localhost', 4001)

with open("my_test.txt", "w") as f:
    f.write(f"This is the exam submission for {my_name}.")

with open("my_test.txt", "rb") as f:
    while chunk := f.read(512):
        udp_client.sendto(b"FILE:" + chunk, server_addr)

udp_client.sendto(b"EOF", server_addr)
print("File submitted. You are now in the Chatroom!")


# --- PHASE 3: UDP CHATROOM ---
def receive_chat():
    while True:
        data, _ = udp_client.recvfrom(1024)
        # Directly print the data (which now includes the sender's name)
        print(f"\n{data.decode()}\nYou: ", end="")

threading.Thread(target=receive_chat, daemon=True).start()

while True:
    chat_msg = input("You: ")
    # Prepend 'my_name' to the message before sending it to the server
    full_msg = f"[{my_name}]: {chat_msg}"
    udp_client.sendto(full_msg.encode(), server_addr)
