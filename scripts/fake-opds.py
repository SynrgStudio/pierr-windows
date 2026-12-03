"""A pretend OPDS 1.2 catalog over a folder of comics, on 127.0.0.1 only, for checking the reader's
servers without Komga or Kavita: a root, series two per page ("next"), a search, books as downloads
and as page streams (PSE), and covers, all behind HTTP Basic sign-in (demo / demo).

    python scripts\\fake-opds.py <comics folder> [--port 49400]

Then add the server http://127.0.0.1:49400/opds in Pierr, user demo, password demo.
A series is a folder; its CBZ files and folders of images are its books (CB7 and CBR: download only).
"""
import argparse
import base64
import html
import mimetypes
import os
import re
import urllib.parse
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

IMAGES = (".jpg", ".jpeg", ".png", ".webp", ".gif")
AUTH = "Basic " + base64.b64encode(b"demo:demo").decode()
NAV = "application/atom+xml;profile=opds-catalog;kind=navigation"
ACQ = "application/atom+xml;profile=opds-catalog;kind=acquisition"


def natural(name):
    return [int(t) if t.isdigit() else t.lower() for t in re.split(r"(\d+)", name)]


class Library:
    def __init__(self, root):
        self.root = root
        self.series = []  # [(title, [book path…])]
        for entry in sorted(os.listdir(root), key=natural):
            folder = os.path.join(root, entry)
            if not os.path.isdir(folder):
                continue
            books = [os.path.join(folder, b) for b in sorted(os.listdir(folder), key=natural)
                     if b.lower().endswith((".cbz", ".cbr", ".cb7")) or os.path.isdir(os.path.join(folder, b))]
            if books:
                self.series.append((entry, books))
        loose = [os.path.join(root, f) for f in sorted(os.listdir(root), key=natural) if f.lower().endswith((".cbz", ".cbr", ".cb7"))]
        if loose:
            self.series.append(("Loose books", loose))
        self.books = [b for _, books in self.series for b in books]

    def pages(self, book):
        if os.path.isdir(book):
            return sorted((f for f in os.listdir(book) if f.lower().endswith(IMAGES)), key=natural)
        if book.lower().endswith(".cbz"):
            with zipfile.ZipFile(book) as z:
                return sorted((n for n in z.namelist() if n.lower().endswith(IMAGES)), key=natural)
        return []

    def page(self, book, n):
        names = self.pages(book)
        if os.path.isdir(book):
            with open(os.path.join(book, names[n]), "rb") as f:
                return f.read(), names[n]
        with zipfile.ZipFile(book) as z:
            return z.read(names[n]), names[n]


def feed(title, self_href, entries, kind, next_href=None):
    links = [f'<link rel="self" href="{self_href}" type="{kind}"/>', f'<link rel="start" href="/opds" type="{NAV}"/>',
             f'<link rel="search" href="/opds/search?q={{searchTerms}}" type="application/atom+xml"/>']
    if next_href:
        links.append(f'<link rel="next" href="{next_href}" type="{kind}"/>')
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<feed xmlns="http://www.w3.org/2005/Atom" xmlns:opds="http://opds-spec.org/2010/catalog" '
            'xmlns:pse="http://vaemendis.net/opds-pse/ns">'
            f'<id>{html.escape(self_href)}</id><title>{html.escape(title)}</title><updated>2026-01-01T00:00:00Z</updated>'
            + "".join(links) + "".join(entries) + "</feed>").encode()


class Handler(BaseHTTPRequestHandler):
    lib: Library = None

    def send(self, body, kind="application/atom+xml;charset=utf-8", status=200):
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def book_entry(self, i):
        book = self.lib.books[i]
        name = os.path.splitext(os.path.basename(book))[0]
        links = [f'<link rel="http://opds-spec.org/image/thumbnail" href="/opds/cover/{i}" type="image/jpeg"/>',
                 f'<link rel="http://opds-spec.org/acquisition" href="/opds/file/{i}" type="{self.book_type(book)}"/>']
        count = len(self.lib.pages(book))
        if count:
            links.append(f'<link rel="http://vaemendis.net/opds-pse/stream" type="image/jpeg" '
                         f'href="/opds/page/{i}/{{pageNumber}}?width={{maxWidth}}" pse:count="{count}"/>')
        return (f'<entry><title>{html.escape(name)}</title><id>urn:fake:book:{i}</id><updated>2026-01-01T00:00:00Z</updated>'
                f'<author><name>Fake Author</name></author>' + "".join(links) + "</entry>")

    @staticmethod
    def book_type(book):
        ext = os.path.splitext(book)[1].lower()
        return {".cbz": "application/vnd.comicbook+zip", ".cbr": "application/vnd.comicbook-rar",
                ".cb7": "application/x-cb7"}.get(ext, "application/zip")

    def do_GET(self):
        if self.headers.get("Authorization") != AUTH:
            self.send_response(401)
            self.send_header("WWW-Authenticate", 'Basic realm="fake-opds"')
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        url = urllib.parse.urlparse(self.path)
        query = urllib.parse.parse_qs(url.query)
        parts = url.path.strip("/").split("/")
        print("GET", self.path, flush=True)
        # For checking how failures and slow answers look: /opds/error/<status>, /opds/slow.
        if len(parts) == 3 and parts[1] == "error":
            return self.send(b"failing on purpose", "text/plain", int(parts[2]))
        if url.path == "/opds/slow":
            import time
            time.sleep(12)
            return self.send(feed("Slow", "/opds/slow", [], NAV))
        if url.path in ("/opds", "/opds/"):
            entry = (f'<entry><title>All series</title><id>urn:fake:series</id><updated>2026-01-01T00:00:00Z</updated>'
                     f'<content type="text">{len(self.lib.series)} series</content>'
                     f'<link rel="subsection" href="/opds/series" type="{NAV}"/></entry>')
            return self.send(feed("Fake library", "/opds", [entry], NAV))
        if url.path == "/opds/series":
            page = int(query.get("page", ["0"])[0])
            chunk = self.lib.series[page * 2:page * 2 + 2]
            start = sum(len(b) for _, b in self.lib.series[:page * 2])
            entries = []
            for n, (title, books) in enumerate(chunk):
                entries.append(f'<entry><title>{html.escape(title)}</title><id>urn:fake:s:{page * 2 + n}</id>'
                               f'<updated>2026-01-01T00:00:00Z</updated><content type="text">{len(books)} books</content>'
                               f'<link rel="subsection" href="/opds/series/{page * 2 + n}" type="{ACQ}"/></entry>')
            more = f"/opds/series?page={page + 1}" if (page + 1) * 2 < len(self.lib.series) else None
            return self.send(feed("All series", self.path, entries, NAV, more))
        if len(parts) == 3 and parts[1] == "series":
            title, books = self.lib.series[int(parts[2])]
            return self.send(feed(title, self.path, [self.book_entry(self.lib.books.index(b)) for b in books], ACQ))
        if url.path == "/opds/search":
            q = query.get("q", [""])[0].lower()
            hits = [i for i, b in enumerate(self.lib.books) if q in os.path.basename(b).lower()]
            return self.send(feed("Search", self.path, [self.book_entry(i) for i in hits], ACQ))
        if len(parts) == 3 and parts[1] == "cover":
            book = self.lib.books[int(parts[2])]
            data, name = self.lib.page(book, 0) if self.lib.pages(book) else (b"", "x.jpg")
            return self.send(data, mimetypes.guess_type(name)[0] or "image/jpeg")
        if len(parts) == 4 and parts[1] == "page":
            data, name = self.lib.page(self.lib.books[int(parts[2])], int(parts[3]))
            return self.send(data, mimetypes.guess_type(name)[0] or "image/jpeg")
        if len(parts) == 3 and parts[1] == "file":
            book = self.lib.books[int(parts[2])]
            if os.path.isdir(book):
                return self.send(b"not a file", "text/plain", 404)
            with open(book, "rb") as f:
                return self.send(f.read(), self.book_type(book))
        self.send(b"not found", "text/plain", 404)

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("folder")
    parser.add_argument("--port", type=int, default=49400)
    args = parser.parse_args()
    Handler.lib = Library(args.folder)
    print(f"Fake OPDS on http://127.0.0.1:{args.port}/opds (demo / demo): "
          f"{len(Handler.lib.series)} series, {len(Handler.lib.books)} books", flush=True)
    ThreadingHTTPServer(("127.0.0.1", args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
