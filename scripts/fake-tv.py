"""A pretend DLNA TV on this computer, to check casting without one (see pierr --check-cast).

Answers SSDP searches, describes itself, takes AVTransport's SOAP commands, and, like a TV,
fetches the video it is given (a ranged request) and the subtitle. Prints each step.
    python scripts/fake-tv.py            # Ctrl+C to stop
    python scripts/fake-tv.py --loopback # 127.0.0.1 only, no SSDP (no firewall prompt):
        $env:PIERR_LAN_HOST='127.0.0.1'; pierr --check-cast <video> http://127.0.0.1:49321/desc.xml
"""
import re
import socket
import struct
import sys
import threading
import time
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HTTP_PORT = 49321
UDN = "uuid:pierr-fake-tv-0001"
state = {"transport": "NO_MEDIA_PRESENT", "uri": "", "pos": 0.0, "since": None, "duration": 600}


def log(*args):
    print(time.strftime("%H:%M:%S"), *args, flush=True)


def lan_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("10.255.255.255", 1))
        return s.getsockname()[0]
    finally:
        s.close()


def position():
    pos = state["pos"]
    if state["transport"] == "PLAYING" and state["since"]:
        pos += time.time() - state["since"]
    return pos


def clock(seconds):
    s = int(seconds)
    return "%d:%02d:%02d" % (s // 3600, s % 3600 // 60, s % 60)


def fetch(url, what, rng="bytes=0-"):
    try:
        req = urllib.request.Request(url, headers={"Range": rng} if rng else {})
        with urllib.request.urlopen(req, timeout=5) as r:
            body = r.read(65536 if rng else -1)
            log("TV fetched", what, r.status, r.headers.get("Content-Type"), r.headers.get("Content-Range") or r.headers.get("Content-Length"), len(body), "bytes read")
            return body
    except Exception as e:
        log("TV could not fetch", what, e)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, body, ctype="text/xml"):
        data = body.encode()
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.reply(f"""<?xml version="1.0"?><root xmlns="urn:schemas-upnp-org:device-1-0"><device>
<deviceType>urn:schemas-upnp-org:device:MediaRenderer:1</deviceType><friendlyName>Fake TV &amp; Co</friendlyName><UDN>{UDN}</UDN>
<serviceList><service><serviceType>urn:schemas-upnp-org:service:AVTransport:1</serviceType><controlURL>/avt</controlURL></service></serviceList>
</device></root>""")

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode()
        action = self.headers.get("SOAPACTION", "").strip('"').split("#")[-1]
        out = ""
        if action == "SetAVTransportURI":
            uri = re.search(r"<CurrentURI>(.*?)</CurrentURI>", body, re.S).group(1).replace("&amp;", "&")
            meta = re.search(r"<CurrentURIMetaData>(.*?)</CurrentURIMetaData>", body, re.S).group(1)
            meta = meta.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", '"').replace("&amp;", "&")
            title = re.search(r"<dc:title>(.*?)</dc:title>", meta)
            sub = re.search(r"<sec:CaptionInfoEx[^>]*>(.*?)</sec:CaptionInfoEx>", meta)
            log("SetAVTransportURI", uri, "title:", title and title.group(1))
            state.update(uri=uri, transport="STOPPED", pos=0.0, since=None)
            threading.Thread(target=fetch, args=(uri, "video")).start()
            if sub:
                srt = fetch(sub.group(1).replace("&amp;", "&"), "subtitle", None)
                if srt:
                    log("subtitle starts:", srt[:60])
        elif action == "Play":
            if state["transport"] != "PLAYING":
                state.update(transport="PLAYING", since=time.time())
            log("Play")
        elif action == "Pause":
            state.update(pos=position(), transport="PAUSED_PLAYBACK", since=None)
            log("Pause at", clock(state["pos"]))
        elif action == "Stop":
            state.update(transport="STOPPED", pos=0.0, since=None)
            log("Stop")
        elif action == "Seek":
            target = re.search(r"<Target>(.*?)</Target>", body).group(1)
            h, m, s = target.split(":")
            state["pos"] = int(h) * 3600 + int(m) * 60 + float(s)
            if state["transport"] == "PLAYING":
                state["since"] = time.time()
            log("Seek to", target)
            # Like a TV: it asks again from where the video now is.
            threading.Thread(target=fetch, args=(state["uri"], "video after seek", "bytes=1000-")).start()
        elif action == "GetPositionInfo":
            out = f"<TrackDuration>{clock(state['duration'])}</TrackDuration><RelTime>{clock(position())}</RelTime>"
        elif action == "GetTransportInfo":
            out = f"<CurrentTransportState>{state['transport']}</CurrentTransportState>"
        self.reply(f"""<?xml version="1.0"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Body>
<u:{action}Response xmlns:u="urn:schemas-upnp-org:service:AVTransport:1">{out}</u:{action}Response></s:Body></s:Envelope>""")


def ssdp(ip):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("", 1900))
    sock.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, struct.pack("4s4s", socket.inet_aton("239.255.255.250"), socket.inet_aton(ip)))
    while True:
        data, addr = sock.recvfrom(4096)
        text = data.decode(errors="replace")
        if text.startswith("M-SEARCH") and ("MediaRenderer" in text or "AVTransport" in text or "ssdp:all" in text):
            st = re.search(r"ST:\s*(\S+)", text, re.I).group(1)
            answer = f"HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=1800\r\nLOCATION: http://{ip}:{HTTP_PORT}/desc.xml\r\nST: {st}\r\nUSN: {UDN}::{st}\r\n\r\n"
            sock.sendto(answer.encode(), addr)
            log("answered a search from", addr[0])


if __name__ == "__main__":
    loopback = "--loopback" in sys.argv
    ip = "127.0.0.1" if loopback else lan_ip()
    if not loopback:
        threading.Thread(target=ssdp, args=(ip,), daemon=True).start()
    log(f"Fake TV on {ip}:{HTTP_PORT}")
    ThreadingHTTPServer((ip if loopback else "0.0.0.0", HTTP_PORT), Handler).serve_forever()
