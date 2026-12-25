#!/usr/bin/env python3
"""Servidor HTTP local usado só pelos testes do atualizador (simula a API/Releases do GitHub)."""
import hashlib, json, sys, time
from http.server import BaseHTTPRequestHandler, HTTPServer

PORT = int(sys.argv[1])
HOST = f"127.0.0.1:{PORT}"
SCEN = "/tmp/vytrix_update_scenario"
GOOD = "/tmp/vytrix_update_pkg_good.zip"
INCOMPLETE = "/tmp/vytrix_update_pkg_incomplete.zip"

def scenario():
    try: return open(SCEN).read().strip()
    except OSError: return "uptodate"

def good():
    return open(GOOD, "rb").read()

def release(tag, pre, assets=True):
    base = f"http://{HOST}/Rafaelxit1/VYTRIX-releases/releases/download/{tag}/"
    g = good()
    a = []
    if assets:
        a = [{"name": "VYTRIX-win-x64.zip", "browser_download_url": base + "VYTRIX-win-x64.zip", "size": len(g), "state": "uploaded"},
             {"name": "release-manifest.json", "browser_download_url": base + "release-manifest.json", "size": 300, "state": "uploaded"}]
    return {"tag_name": tag, "prerelease": pre, "draft": False, "body": "Notas de teste", "assets": a}

class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def send_bytes(self, data, ctype="application/octet-stream"):
        self.send_response(200); self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data))); self.end_headers(); self.wfile.write(data)

    def do_GET(self):
        p = self.path
        s = scenario()
        if p.startswith("/repo"):
            if s == "private":
                self.send_response(404); self.send_header("Content-Type", "application/json")
                body = b'{"message":"Not Found"}'
                self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
                return
            return self.send_bytes(json.dumps({"full_name": "Rafaelxit1/VYTRIX-releases", "private": False}).encode(), "application/json")
        if p.startswith("/api"):
            if s in ("noreleases", "private"):
                self.send_response(404); self.send_header("Content-Type", "application/json")
                body = b'{"message":"Not Found"}'
                self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
                return
            if s == "uptodate": obj = release("v0.2.0", False)
            elif s == "newer": obj = release("v0.3.0", False)
            elif s == "noassets": obj = release("v0.3.0", False, assets=False)
            elif s == "badmanifest": obj = release("v0.3.0", False)
            elif s == "prerelease": obj = [release("v0.4.0", True)]
            else: obj = release("v0.2.0", False)
            return self.send_bytes(json.dumps(obj).encode(), "application/json")
        if p.endswith("/release-manifest.json"):
            tag = p.split("/")[-2]
            g = good()
            m = {"version": tag[1:], "tag": tag, "platform": "linux-x64" if s == "badmanifest" else "windows-x64",
                 "package": "VYTRIX-win-x64.zip", "size": len(g), "sha256": hashlib.sha256(g).hexdigest(), "releaseNotes": "n"}
            return self.send_bytes(json.dumps(m).encode(), "application/json")
        if p.endswith("/VYTRIX-win-x64.zip") or p == "/pkg/good.zip":
            return self.send_bytes(good())
        if p == "/pkg/incomplete.zip":
            return self.send_bytes(open(INCOMPLETE, "rb").read())
        if p == "/pkg/notzip.zip":
            return self.send_bytes(b"q" * 1000)
        if p == "/pkg/truncated.zip":
            g = good()
            self.send_response(200); self.send_header("Content-Length", str(len(g))); self.end_headers()
            self.wfile.write(g[: len(g) // 2]); self.wfile.flush(); self.close_connection = True
            return
        if p == "/pkg/nolength.zip":
            g = good()
            self.send_response(200); self.end_headers()   # HTTP/1.0: sem Content-Length, fecha no fim
            for i in range(0, len(g), 8192): self.wfile.write(g[i:i + 8192]); self.wfile.flush(); time.sleep(0.005)
            self.close_connection = True
            return
        if p == "/pkg/slow.zip":
            g = good()
            self.send_response(200); self.send_header("Content-Length", str(len(g))); self.end_headers()
            step = max(len(g) // 30, 1)
            for i in range(0, len(g), step): self.wfile.write(g[i:i + step]); self.wfile.flush(); time.sleep(0.02)
            return
        self.send_response(404); self.send_header("Content-Length", "0"); self.end_headers()

HTTPServer(("127.0.0.1", PORT), H).serve_forever()
