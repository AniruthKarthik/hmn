import socket
import threading
import signal

class TCPServer:
    def __init__(self, host="127.0.0.1", port=6000):
        self.host = host
        self.port = port
        self.server_socket = None
        self.shutdown_event = threading.Event()
        self.clients = set()
        self.lock = threading.Lock()

    def start(self):
        try:
            signal.signal(signal.SIGINT, lambda s, f: self.stop())
            signal.signal(signal.SIGTERM, lambda s, f: self.stop())
        except ValueError:
            pass

        self.server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.server_socket.bind((self.host, self.port))
        self.server_socket.listen()
        self.server_socket.settimeout(1.0)
        print(f"Server listening on {self.host}:{self.port}")

        while not self.shutdown_event.is_set():
            try:
                conn, addr = self.server_socket.accept()
            except (socket.timeout, OSError):
                continue

            with self.lock:
                self.clients.add(conn)
            threading.Thread(target=self._handle_client, args=(conn, addr), daemon=True).start()

        self.stop()

    def _handle_client(self, conn, addr):
        try:
            rfile = conn.makefile("r", encoding="utf-8")
            while not self.shutdown_event.is_set():
                line = rfile.readline()
                if not line:
                    break
                conn.sendall(f"ACK: {line.strip()}\n".encode("utf-8"))
        except Exception:
            pass
        finally:
            self._close_socket(conn)

    def _close_socket(self, sock):
        if not sock:
            return
        with self.lock:
            self.clients.discard(sock)
        try:
            sock.shutdown(socket.SHUT_RDWR)
        except Exception:
            pass
        try:
            sock.close()
        except Exception:
            pass

    def stop(self):
        if self.shutdown_event.is_set():
            return
        self.shutdown_event.set()
        with self.lock:
            conns = list(self.clients)
        for conn in conns:
            self._close_socket(conn)
        self._close_socket(self.server_socket)
        self.server_socket = None

if __name__ == "__main__":
    server = TCPServer()
    server.start()
