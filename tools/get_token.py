#!/usr/bin/env python3
"""
One-time Spotify sign-in on your PC. Prints a refresh token you can paste into
Lyricue/secrets.h (SPOTIFY_REFRESH_TOKEN) for Wokwi, the PC simulator, or a real board.

    python tools/get_token.py --client-id XXX --client-secret YYY
    (or set SPOTIFY_CLIENT_ID / SPOTIFY_CLIENT_SECRET)

Uses the same Redirect URI as the device: http://127.0.0.1:8888/callback
Standard library only.
"""
import argparse
import base64
import http.server
import json
import os
import secrets
import sys
import threading
import urllib.parse
import urllib.request
import webbrowser

REDIRECT = "http://127.0.0.1:8888/callback"
SCOPES = "user-read-currently-playing user-read-playback-state"


def exchange(code, cid, secret):
    body = urllib.parse.urlencode({"grant_type": "authorization_code", "code": code,
                                   "redirect_uri": REDIRECT}).encode()
    req = urllib.request.Request("https://accounts.spotify.com/api/token", data=body, method="POST")
    req.add_header("Authorization", "Basic " + base64.b64encode(f"{cid}:{secret}".encode()).decode())
    req.add_header("Content-Type", "application/x-www-form-urlencoded")
    try:
        with urllib.request.urlopen(req, timeout=15) as r:
            return json.load(r)
    except urllib.error.HTTPError as e:
        sys.exit(f"token exchange failed: HTTP {e.code} {e.read().decode(errors='replace')}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--client-id", default=os.environ.get("SPOTIFY_CLIENT_ID"))
    ap.add_argument("--client-secret", default=os.environ.get("SPOTIFY_CLIENT_SECRET"))
    ap.add_argument("--no-browser", action="store_true", help="print the URL instead of opening a browser")
    args = ap.parse_args()
    if not args.client_id or not args.client_secret:
        ap.error("client id and secret are required (flags or env vars)")

    state = secrets.token_hex(8)
    result = {}

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            u = urllib.parse.urlparse(self.path)
            if u.path != "/callback":
                self.send_response(404); self.end_headers(); return
            q = urllib.parse.parse_qs(u.query)
            if q.get("state", [""])[0] != state:
                result["error"] = "state mismatch"
            elif "error" in q:
                result["error"] = q["error"][0]
            else:
                result["code"] = q.get("code", [""])[0]
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            msg = "Done - you can close this tab." if "code" in result else "Sign-in failed: " + result.get("error", "")
            self.wfile.write(f"<h2>Lyricue</h2><p>{msg}</p>".encode())
            threading.Thread(target=self.server.shutdown, daemon=True).start()

        def log_message(self, *a):
            pass

    try:
        srv = http.server.HTTPServer(("127.0.0.1", 8888), Handler)
    except OSError as e:
        sys.exit(f"can't listen on 127.0.0.1:8888 ({e}) - is something else using that port?")

    url = "https://accounts.spotify.com/authorize?" + urllib.parse.urlencode({
        "response_type": "code", "client_id": args.client_id, "scope": SCOPES,
        "redirect_uri": REDIRECT, "state": state})
    print("Sign in with Spotify:\n  " + url + "\n")
    if not args.no_browser:
        webbrowser.open(url)
    print("Waiting for the redirect on 127.0.0.1:8888 ...")
    srv.serve_forever()

    if "code" not in result:
        sys.exit("sign-in failed: " + result.get("error", "unknown"))
    tok = exchange(result["code"], args.client_id, args.client_secret)
    rt = tok.get("refresh_token")
    if not rt:
        sys.exit("no refresh_token in response: " + json.dumps(tok))
    print("\nRefresh token (keep it secret):\n")
    print(rt)
    print('\nPaste into Lyricue/secrets.h (copy secrets.example.h first):\n  #define SPOTIFY_REFRESH_TOKEN  "' + rt + '"')


if __name__ == "__main__":
    main()
