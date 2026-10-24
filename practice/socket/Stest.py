import socket
import threading

tcp_server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
tcp_server.bind(('localhost', 4000))
tcp_server.listen(5)

udp_server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
udp_server.bind(('localhost', 4001))
chat_clients = set()

def conduct_test(conn, addr):
    conn.sendall(b"Enter name: ")
    name = conn.recv(1024).decode().strip()

    ques = ["Q1: press 1\n> ", "Q2: press 2\n> ", "Q3: press 3\n> "]
    ans = ['1', '2', '3']
    score = 0

    for i in range(3):
        conn.sendall(ques[i].encode())
        sol = conn.recv(1024).decode().strip()
        if sol == ans[i]:
            score += 1

    print(f"Student: {name} | Score: {score}")
    conn.sendall(f"Your score: {score}. Switch to UDP (Port 4001) for File & Chat.\n".encode())
    conn.close()

def handle_udp():
    while True:
        data, addr = udp_server.recvfrom(1024)
        chat_clients.add(addr)

        if data.startswith(b"FILE:"):
            with open(f"submission_{addr[1]}.txt", "ab") as f:
                f.write(data[5:])
        elif data == b"EOF":
            print(f"--- File transfer complete for {addr} ---")
        else:
            # It's a chat message (now containing the student's name)
            print(f"Broadcasting: {data.decode(errors='ignore')}")
            for client in chat_clients:
                if client != addr:
                    udp_server.sendto(data, client)

threading.Thread(target=handle_udp, daemon=True).start()

print("Server is running...")
while True:
    conn, addr = tcp_server.accept()
    threading.Thread(target=conduct_test, args=(conn, addr)).start()
