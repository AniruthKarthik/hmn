import socket
import threading

class TeacherServer:
    def __init__(self, host="0.0.0.0", port=5000):
        self.host = host
        self.port = port
        self.server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.students = {}
        self.lock = threading.Lock()
        self.question_number = 0
        self.current_question = None
        self.responses = {}

    def start(self):
        self.server_socket.bind((self.host, self.port))
        self.server_socket.listen()
        print(f"Teacher server listening on {self.host}:{self.port}")
        threading.Thread(target=self._accept_loop, daemon=True).start()
        self._console()

    def _accept_loop(self):
        while True:
            try:
                conn, addr = self.server_socket.accept()
                name = conn.recv(1024).decode("utf-8").strip()
                if not name:
                    conn.close()
                    continue
                with self.lock:
                    self.students[conn] = name
                print(f"[+] {name} connected")
                conn.sendall(b"REGISTERED|Connected to teacher.\n")
                threading.Thread(target=self._handle_student, args=(conn,), daemon=True).start()
            except Exception:
                break

    def _handle_student(self, conn):
        try:
            rfile = conn.makefile("r", encoding="utf-8")
            while True:
                line = rfile.readline()
                if not line:
                    break
                self._process_message(conn, line.strip())
        except Exception:
            pass
        finally:
            self._remove_student(conn)

    def _process_message(self, conn, message):
        parts = message.split("|", 2)
        if len(parts) == 3 and parts[0] == "ANSWER":
            q_num, answer = int(parts[1]), parts[2]
            with self.lock:
                name = self.students.get(conn)
                if name and q_num == self.question_number and name not in self.responses:
                    self.responses[name] = answer
                    print(f"[ANSWER] {name}: {answer}")
                    conn.sendall(b"RECEIVED|Answer recorded.\n")

    def _console(self):
        while True:
            choice = input("\n1. Ask question\n2. Show students\n3. Exit\nChoice: ").strip()
            if choice == "1":
                self.ask_question()
            elif choice == "2":
                with self.lock:
                    print("Students:", list(self.students.values()))
            elif choice == "3":
                self.stop()
                break

    def ask_question(self):
        with self.lock:
            if not self.students:
                print("No students connected.")
                return
        q_text = input("Question: ").strip()
        if not q_text:
            return

        with self.lock:
            self.question_number += 1
            self.current_question = q_text
            self.responses = {}
            msg = f"QUESTION|{self.question_number}|{q_text}\n".encode("utf-8")
            conns = list(self.students.keys())

        for conn in conns:
            try:
                conn.sendall(msg)
            except Exception:
                self._remove_student(conn)

        self.wait_for_responses()

    def wait_for_responses(self):
        while True:
            with self.lock:
                if len(self.responses) >= len(self.students):
                    break
            threading.Event().wait(0.5)

        print("\nAll responses received:")
        with self.lock:
            for name, ans in self.responses.items():
                print(f" - {name}: {ans}")

    def _remove_student(self, conn):
        with self.lock:
            name = self.students.pop(conn, None)
        if name:
            print(f"[-] {name} disconnected")
        try:
            conn.shutdown(socket.SHUT_RDWR)
            conn.close()
        except Exception:
            pass

    def stop(self):
        with self.lock:
            conns = list(self.students.keys())
        for conn in conns:
            try:
                conn.sendall(b"SERVER_CLOSED|Teacher ended the session.\n")
            except Exception:
                pass
            self._remove_student(conn)
        try:
            self.server_socket.close()
        except Exception:
            pass

if __name__ == "__main__":
    server = TeacherServer()
    server.start()
