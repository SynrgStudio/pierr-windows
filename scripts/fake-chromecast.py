"""A pretend Chromecast on 127.0.0.1, to check casting without one (see pierr --check-cast).

Speaks the Cast protocol over TLS (a throwaway self-signed certificate made with openssl): opens
the Default Media Receiver, loads what it is given and, like a Chromecast, fetches the video (a
ranged request) and the WebVTT subtitle; then plays, pauses, seeks and stops, printing each step.
    python scripts/fake-chromecast.py     # Ctrl+C to stop
        $env:PIERR_LAN_HOST='127.0.0.1'; pierr --check-cast <video> cast://127.0.0.1:48009
"""
import json
import os
import shutil
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request

PORT = 48009
APP = "CC1AD845"


def log(*args):
    print(time.strftime("%H:%M:%S"), *args, flush=True)


def varint(v):
    out = b""
    while True:
        b = v & 0x7F
        v >>= 7
        out += bytes([b | (0x80 if v else 0)])
        if not v:
            return out


def read_varint(data, pos):
    v, shift = 0, 0
    while True:
        b = data[pos]
        pos += 1
        v |= (b & 0x7F) << shift
        shift += 7
        if not b & 0x80:
            return v, pos


def encode(source, dest, ns, payload):
    body = b"\x08\x00"
    for field, text in ((2, source), (3, dest), (4, ns)):
        raw = text.encode()
        body += varint(field << 3 | 2) + varint(len(raw)) + raw
    body += b"\x28\x00"
    raw = json.dumps(payload).encode()
    body += varint(6 << 3 | 2) + varint(len(raw)) + raw
    return struct.pack(">I", len(body)) + body


def decode(body):
    fields, pos = {}, 0
    while pos < len(body):
        key, pos = read_varint(body, pos)
        if key & 7 == 0:
            _, pos = read_varint(body, pos)
        else:
            length, pos = read_varint(body, pos)
            fields[key >> 3] = body[pos:pos + length].decode()
            pos += length
    return fields.get(2, ""), fields.get(3, ""), fields.get(4, ""), json.loads(fields.get(6, "{}") or "{}")


def fetch(url, what, ranged):
    try:
        req = urllib.request.Request(url, headers={"Range": "bytes=0-65535"} if ranged else {})
        with urllib.request.urlopen(req, timeout=10) as r:
            body = r.read()
            log(f"fetched {what}: {r.status} {r.headers.get('Content-Type')} {len(body)} bytes")
            return body
    except Exception as e:
        log(f"fetch {what} failed: {e}")


class Session:
    def __init__(self, conn):
        self.conn = conn
        self.state = "IDLE"
        self.pos = 0.0
        self.since = None
        self.duration = 600.0

    def now(self):
        return self.pos + (time.time() - self.since if self.state == "PLAYING" and self.since else 0)

    def send(self, dest, ns, payload, source="receiver-0"):
        self.conn.sendall(encode(source, dest, ns, payload))

    def media_status(self, dest, request_id=0):
        self.send(dest, "urn:x-cast:com.google.cast.media", {"type": "MEDIA_STATUS", "requestId": request_id, "status": [{
            "mediaSessionId": 1, "playerState": self.state, "currentTime": self.now(), "media": {"duration": self.duration}}]}, "web-1")

    def handle(self, source, dest, ns, p):
        kind = p.get("type")
        rid = p.get("requestId", 0)
        if ns.endswith("heartbeat"):
            if kind == "PING":
                self.send(source, ns, {"type": "PONG"})
            return
        if kind != "GET_STATUS":
            log(f"{kind} to {dest}" + (f" at {p['currentTime']:.1f} s" if "currentTime" in p else ""))
        if kind == "LAUNCH":
            self.send(source, "urn:x-cast:com.google.cast.receiver", {"type": "RECEIVER_STATUS", "requestId": rid, "status": {
                "applications": [{"appId": APP, "transportId": "web-1", "sessionId": "session-1", "displayName": "Default Media Receiver"}]}})
        elif kind == "LOAD":
            media = p["media"]
            log(f"  {media['contentType']} {media['metadata'].get('title')!r}, image: {bool(media['metadata'].get('images'))}")
            fetch(media["contentId"], "video", True)
            for track in media.get("tracks", []):
                body = fetch(track["trackContentId"], "subtitle", False)
                if body:
                    log("  subtitle starts:", body[:40])
            self.pos, self.since, self.state = p.get("currentTime", 0), time.time(), "PLAYING"
            self.media_status(source, rid)
        elif kind == "PAUSE":
            self.pos, self.state = self.now(), "PAUSED"
            self.media_status(source, rid)
        elif kind == "PLAY":
            self.since, self.state = time.time(), "PLAYING"
            self.media_status(source, rid)
        elif kind == "SEEK":
            self.pos, self.since = p["currentTime"], time.time()
            self.media_status(source, rid)
        elif kind == "GET_STATUS":
            self.media_status(source, rid)
        elif kind == "STOP" and ns.endswith("media"):
            self.pos, self.state = self.now(), "IDLE"
            self.media_status(source, rid)


def serve(conn):
    session = Session(conn)
    buf = b""
    try:
        while True:
            chunk = conn.recv(65536)
            if not chunk:
                break
            buf += chunk
            while len(buf) >= 4:
                (length,) = struct.unpack(">I", buf[:4])
                if len(buf) < 4 + length:
                    break
                session.handle(*decode(buf[4:4 + length]))
                buf = buf[4 + length:]
    except (ConnectionError, ssl.SSLError):
        pass
    log("sender left")


def main():
    folder = tempfile.mkdtemp()
    cert, key = os.path.join(folder, "c.pem"), os.path.join(folder, "k.pem")
    # openssl: on PATH, or Git for Windows' own.
    candidates = [r"C:\Program Files\Git\usr\bin\openssl.exe", r"C:\Program Files\Git\mingw64\bin\openssl.exe"]
    openssl = shutil.which("openssl") or next((c for c in candidates if os.path.exists(c)), "openssl")
    subprocess.run([openssl, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", cert,
                    "-days", "1", "-subj", "/CN=fake-chromecast"], check=True, capture_output=True)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    server = socket.socket()
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(("127.0.0.1", PORT))
    server.listen()
    log(f"fake Chromecast on 127.0.0.1:{PORT}")
    while True:
        raw, _ = server.accept()
        try:
            conn = context.wrap_socket(raw, server_side=True)
        except ssl.SSLError as e:
            log("TLS failed:", e)
            continue
        log("sender connected")
        threading.Thread(target=serve, args=(conn,), daemon=True).start()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
