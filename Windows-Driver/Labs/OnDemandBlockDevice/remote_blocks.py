"""Single-request loopback TCP demonstration, not a production LAN service."""
import argparse
import socket
import struct
import time
from blockstore import (canonical, digest, load_manifest, local_block,
                        check_index, verify)

HOST = "127.0.0.1"
PORT = 9876
REQ = struct.Struct("!4s32sQ")  # magic, image ID, unsigned block index
RESP = struct.Struct("!BI")     # status, payload length
LIMIT = 3.0


def remaining(deadline):
    seconds = deadline - time.monotonic()
    if seconds <= 0:
        raise TimeoutError("deadline expired")
    return seconds


def receive_exact(s, n, deadline):
    data = bytearray()
    while len(data) < n:
        s.settimeout(remaining(deadline))
        part = s.recv(n - len(data))
        if not part:
            raise EOFError("connection closed early")
        data.extend(part)
    return bytes(data)


def send_exact(s, data, deadline):
    s.settimeout(remaining(deadline))
    s.sendall(data)
    remaining(deadline)


def image_id(m):
    return bytes.fromhex(digest(canonical(m)))


def serve(image, m, delay=0):
    with socket.socket() as server:
        server.bind((HOST, PORT))
        server.listen(8)
        print("loopback server listening", flush=True)
        while True:
            s, _ = server.accept()
            with s:
                deadline = time.monotonic() + LIMIT
                try:
                    magic, ident, idx = REQ.unpack(
                        receive_exact(s, REQ.size, deadline))
                    if magic != b"BLK1" or ident != image_id(m):
                        send_exact(s, RESP.pack(1, 0), deadline)
                        continue
                    check_index(m, idx)
                    if delay:
                        time.sleep(delay)
                    data = local_block(image, m, idx)
                    send_exact(s, RESP.pack(0, len(data)) + data, deadline)
                except (OSError, ValueError, EOFError):
                    try:
                        send_exact(s, RESP.pack(1, 0), deadline)
                    except OSError:
                        pass


def remote_block(m, idx, deadline=None):
    n = check_index(m, idx)
    if deadline is None:
        deadline = time.monotonic() + LIMIT
    with socket.create_connection((HOST, PORT), remaining(deadline)) as s:
        send_exact(s, REQ.pack(b"BLK1", image_id(m), idx), deadline)
        status, length = RESP.unpack(receive_exact(s, RESP.size, deadline))
        if status != 0 or length != n:
            raise IOError("server rejected request or invalid length")
        return verify(m, idx, receive_exact(s, length, deadline))


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("image")
    p.add_argument("manifest")
    p.add_argument("--delay", type=float, default=0)
    a = p.parse_args()
    if not 0 <= a.delay <= 5:
        p.error("delay must be 0..5 seconds")
    serve(a.image, load_manifest(a.manifest), a.delay)
