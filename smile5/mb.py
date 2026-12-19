"""mb.py - a tiny read-only Modbus TCP client (function 03 only).  Nothing here can write."""
import socket, struct, time

class Client:
    def __init__(self, host="192.168.1.145", port=502, unit=0x55, timeout=6):
        self.addr, self.unit, self.timeout, self.tid, self.s = (host, port), unit, timeout, 0, None

    def _sock(self):
        if self.s is None:
            self.s = socket.create_connection(self.addr, timeout=self.timeout)
        return self.s

    def read(self, start, count):
        """Returns (list of values, None), or (None, reason) - reason is 'exception N' or 'timeout'."""
        self.tid = (self.tid + 1) & 0xFFFF
        req = struct.pack(">HHHBBHH", self.tid, 0, 6, self.unit, 3, start, count)
        try:
            s = self._sock(); s.sendall(req)
            head = self._recv(s, 7)
            tid, _, length, _ = struct.unpack(">HHHB", head)
            body = self._recv(s, length - 1)
            if tid != self.tid:
                self.close(); return None, "out of step"
            if body[0] & 0x80:
                return None, f"exception {body[1]}"
            n = body[1] // 2
            return list(struct.unpack(f">{n}H", body[2:2 + 2 * n])), None
        except (socket.timeout, OSError):
            self.close(); return None, "timeout"

    @staticmethod
    def _recv(s, n):
        b = b""
        while len(b) < n:
            c = s.recv(n - len(b))
            if not c: raise OSError("closed")
            b += c
        return b

    def close(self):
        if self.s: self.s.close()
        self.s = None
