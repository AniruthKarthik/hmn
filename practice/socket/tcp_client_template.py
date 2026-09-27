import socket
import signal
import sys
import threading

class TCPClient:
    def __init__(self, host="127.0.0.1", port=6000, timeout=5.0):
        self.host = host
        self.port = port
        self.timeout = timeout
        self.sock = None
        self.rfile = None
        self.shutdown_event = threading.Event()

    def __enter__(self):
        if self.connect():
            return self
        raise ConnectionError(f"Could not connect to {self.host}:{self.port}")

    def __exit__(self, exc_type, exc_val, exc_tb):
        self.close()

    def connect(self):
        try:
            signal.signal(signal.SIGINT, lambda s, f: (self.close(), sys.exit(0)))
            signal.signal(signal.SIGTERM, lambda s, f: (self.close(), sys.exit(0)))
        except ValueError:
            pass

        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.sock.settimeout(self.timeout)
            self.sock.connect((self.host, self.port))
            self.rfile = self.sock.makefile("r", encoding="utf-8")
            return True
        except Exception:
            self.close()
            return False

    def send_message(self, message):
        if not self.sock or self.shutdown_event.is_set():
            return None
        try:
            self.sock.sendall((message.rstrip("\r\n") + "\n").encode("utf-8"))
            response = self.rfile.readline()
            if not response:
                self.close()
                return None
            return response.strip()
        except Exception:
            self.close()
            return None

    def close(self):
        if self.shutdown_event.is_set() and not self.sock:
            return
        self.shutdown_event.set()
        for res in (self.rfile, self.sock):
            if res:
                try:
                    if res is self.sock:
                        res.shutdown(socket.SHUT_RDWR)
                    res.close()
                except Exception:
                    pass
        self.rfile = self.sock = None

if __name__ == "__main__":
    client = TCPClient()
    if client.connect():
        try:
            reply = client.send_message("Hello")
            print("Received:", reply)
        finally:
            client.close()
