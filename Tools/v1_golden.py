#!/usr/bin/env python3
"""Record what the v1 server (NDS-mystery-gift server/app.py, Flask behind wsgiref with HTTP/1.0, proven on Gen 4
hardware in March 2026) answers to a Gen 4 session, byte for byte, into Test/Vectors/v1_gen4.json.

The clock is frozen and the event is synthetic (the .myg of formats.json's g4_myg_from_pcd): no real event bytes.
Needs Flask:  python3 -m venv venv && venv/bin/pip install flask
Usage:        venv/bin/python -I Tools/v1_golden.py <NDS-mystery-gift>/server/app.py Test/Vectors/formats.json > Test/Vectors/v1_gen4.json
"""

import base64
import datetime as dt
import importlib.util
import json
import os
import socket
import sys
import tempfile
import threading
import wsgiref.handlers

NOW = dt.datetime(2026, 12, 7, 18, 30, 0, tzinfo=dt.timezone.utc)
app_path, formats_path = sys.argv[1], sys.argv[2]

myg = next(bytes.fromhex(f["input_hex"]) for f in json.load(open(formats_path))["files"] if f["ref"] == "g4_myg_from_pcd")
events = tempfile.mkdtemp()
os.makedirs(os.path.join(events, "gen4"))
NAME = "44dpp.myg"
with open(os.path.join(events, "gen4", NAME), "wb") as f:
    f.write(myg)
os.environ["EVENTS_DIR"] = events

spec = importlib.util.spec_from_file_location("v1app", app_path)
v1 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(v1)  # the __main__ block does not run


class FrozenDatetime(dt.datetime):
    @classmethod
    def now(cls, tz=None):
        return NOW


v1.datetime = FrozenDatetime
wsgiref.handlers.format_date_time = lambda t: "Mon, 07 Dec 2026 18:30:00 GMT"
v1.log.disabled = True


class HTTP10Handler(v1.WSGIRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *args):
        pass


server = v1.WSGIServer(("127.0.0.1", 0), HTTP10Handler)
server.set_app(v1.app)
threading.Thread(target=server.serve_forever, daemon=True).start()
port = server.server_address[1]


def b64(s):
    return base64.b64encode(s.encode()).decode().replace("+", ".").replace("/", "-").replace("=", "*")


def call(method, path, fields):
    body = "&".join(f"{k}={b64(v)}" for k, v in fields).encode()
    req = f"{method} {path} HTTP/1.0\r\nHost: x\r\nContent-Length: {len(body)}\r\n\r\n".encode() + body
    with socket.create_connection(("127.0.0.1", port)) as s:
        s.sendall(req)
        out = b""
        while chunk := s.recv(65536):
            out += chunk
    return body, out


g = [("gamecd", "CPUF")]
cases = [
    ("nas login", "POST", "/ac", [("action", "login"), *g, ("userid", "0000000000002")]),
    ("nas svcloc", "POST", "/ac", [("action", "SVCLOC"), ("svc", "9000"), *g]),
    ("nas pr", "POST", "/pr", [("words", "test"), *g]),
    ("dls1 count", "POST", "/download", [("action", "count"), *g]),
    ("dls1 list", "POST", "/download", [("action", "list"), *g]),
    ("dls1 contents", "POST", "/download", [("action", "contents"), *g, ("contents", NAME)]),
]
out = []
for name, method, path, fields in cases:
    body, wire = call(method, path, fields)
    out.append({"name": name, "method": method, "path": path, "body": body.decode(), "v1_wire_hex": wire.hex()})
server.shutdown()
json.dump({"about": "v1 server answers (Server header included as v1 sent it), clock frozen at 2026-12-07T18:30:00Z; "
                    "event = formats.json g4_myg_from_pcd served as " + NAME,
           "now": int(NOW.timestamp()), "event_ref": "g4_myg_from_pcd", "v1_event_name": NAME, "cases": out},
          sys.stdout, indent=1)
print()
