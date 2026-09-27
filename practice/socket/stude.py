import socket

class StudentClient:
    def __init__(self, host="127.0.0.1", port=5000):
        self.host = host
        self.port = port
        self.sock = None
        self.name = None

    def connect(self):
        self.name = input("Enter your name: ").strip()
        if not self.name:
            return False
        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.sock.connect((self.host, self.port))
            self.sock.sendall(f"{self.name}\n".encode("utf-8"))
            return True
        except Exception as e:
            print(f"Connection failed: {e}")
            return False

    def run(self):
        if not self.connect():
            return
        try:
            rfile = self.sock.makefile("r", encoding="utf-8")
            while True:
                line = rfile.readline()
                if not line:
                    print("Disconnected from teacher.")
                    break
                self._process_message(line.strip())
        except Exception as e:
            print(f"Error: {e}")
        finally:
            self.close()

    def _process_message(self, message):
        parts = message.split("|", 2)
        msg_type = parts[0]

        if msg_type == "REGISTERED":
            print(f"[CONNECTED] {parts[1]}")
        elif msg_type == "QUESTION" and len(parts) == 3:
            q_num, question = int(parts[1]), parts[2]
            print(f"\nQuestion #{q_num}: {question}")
            answer = input("Your answer: ").strip()
            try:
                self.sock.sendall(f"ANSWER|{q_num}|{answer}\n".encode("utf-8"))
            except Exception as e:
                print(f"Failed to send answer: {e}")
        elif msg_type in ("RECEIVED", "ERROR"):
            print(f"[{msg_type}] {parts[1]}")
        elif msg_type == "SERVER_CLOSED":
            print("Session ended by teacher.")

    def close(self):
        if self.sock:
            try:
                self.sock.shutdown(socket.SHUT_RDWR)
                self.sock.close()
            except Exception:
                pass
            self.sock = None

if __name__ == "__main__":
    client = StudentClient()
    client.run()
