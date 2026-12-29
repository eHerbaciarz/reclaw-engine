"""Two-player UDP relay for ReClaw network races. Python 3.9+."""
import argparse
import secrets
import socket
import time
from dataclasses import dataclass

HEADER = b"CLWR\x01"
READY, GO, STATE, FINISH, LEAVE = range(5, 10)
CREATE, JOIN, CODE, PAIRED, ERROR, START, LAUNCH, PING, PONG = range(10, 19)
PROGRESS, OBJECTIVE, SHOT = 19, 20, 21
MAX_ROOMS = 512


@dataclass
class Room:
    code: bytes
    host: tuple
    level: bytes
    guest: tuple = None
    started: bool = False


class Relay:
    def __init__(self, sock):
        self.sock = sock
        self.rooms = {}
        self.clients = {}
        self.seen = {}
        self.limits = {}

    def send(self, addr, kind, payload=b""):
        try:
            self.sock.sendto(HEADER + bytes([kind]) + payload, addr)
        except OSError:
            pass  # UDP delivery is best effort.

    def remove(self, room, departed=None):
        self.rooms.pop(room.code, None)
        for addr in (room.host, room.guest):
            if addr:
                self.clients.pop(addr, None)
                self.seen.pop(addr, None)
                if addr != departed:
                    self.send(addr, LEAVE)

    def expire(self, now):
        for room in list(self.rooms.values()):
            ttl = 90 if room.started else 15
            if any(addr and now - self.seen[addr] > ttl for addr in (room.host, room.guest)):
                self.remove(room)
        self.limits.clear()

    def handle(self, packet, addr, now):
        if not 6 <= len(packet) <= 275 or not packet.startswith(HEADER):
            return
        kind, data = packet[5], packet[6:]
        key = (addr[0], kind in (CREATE, JOIN, START))
        if key not in self.limits and len(self.limits) >= 4096:
            return
        self.limits[key] = self.limits.get(key, 0) + 1
        if self.limits[key] > (16 if key[1] else 240):
            return

        room = self.clients.get(addr)
        if room is None:
            if kind == CREATE and len(data) == 2 and 1 <= data[0] <= 14 and data[1] <= 11:
                if data[1] in (4, 5, 6) and data[0] != 1:
                    return self.send(addr, ERROR)
                if len(self.rooms) >= MAX_ROOMS:
                    return self.send(addr, ERROR)
                while True:
                    code = f"{secrets.randbelow(1000000):06d}".encode()
                    if code not in self.rooms:
                        break
                room = Room(code, addr, data)
                self.rooms[code] = room
            elif kind == JOIN and len(data) == 7 and data[6] == 2 and data[:6].isdigit():
                room = self.rooms.get(data[:6])
                if not room or room.guest:
                    return self.send(addr, ERROR)
                room.guest = addr
            else:
                return
            self.clients[addr] = room

        host = addr == room.host
        other = room.guest if host else room.host
        if kind == LEAVE:
            return self.remove(room, addr)
        if kind in (CREATE, JOIN, START):
            if not ((host and kind == CREATE and data == room.level) or
                    (not host and kind == JOIN and data == room.code + b"\x02") or
                    (host and kind == START and room.guest and not data)):
                return
            self.seen[addr] = now
            if kind == START:
                room.started = True
                self.send(other, LAUNCH, room.level)
            if room.started:
                self.send(addr, LAUNCH, room.level)
            elif room.guest:
                self.send(addr, PAIRED, room.level)
            else:
                self.send(addr, CODE, room.code)
            return
        if not room.started:
            return
        if kind == PING and len(data) == 4:
            return self.send(addr, PONG, data)
        if ((kind == READY and len(data) == int(bool(room.level[1]))) or (kind == GO and host and len(data) == int(bool(room.level[1]))) or
                (kind == FINISH and room.level[1] == 0 and len(data) == 4) or
                (kind == PROGRESS and room.level[1] and not host and len(data) == 10) or
                (kind == OBJECTIVE and room.level[1] and host and len(data) == 20) or
                (kind == SHOT and room.level[1] in (10, 11) and len(data) == 13) or
                (kind == STATE and len(data) >= 14 and len(data) == 14 + data[8])):
            self.seen[addr] = now
            self.send(other, kind, data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=47812)
    args = parser.parse_args()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((args.bind, args.port))
        sock.settimeout(1)
        relay = Relay(sock)
        sweep = time.monotonic()
        print("ReClaw UDP", sock.getsockname(), flush=True)
        while True:
            now = time.monotonic()
            if now - sweep >= 1:
                relay.expire(now)
                sweep = now
            try:
                packet, addr = sock.recvfrom(65535)
            except (socket.timeout, ConnectionResetError):
                continue
            relay.handle(packet, addr, time.monotonic())


if __name__ == "__main__":
    main()
