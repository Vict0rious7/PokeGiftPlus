#!/usr/bin/env python3
"""Play a DS against a running PokeGiftPlus (headless or window) over plain HTTP: DNS (UDP and TCP, the root query),
conntest, NAS login + SVCLOC, then DLS1 count -> list -> contents, and check what comes back. Gen 5 codes go the way
the emulator harness saw it: GameSpy check (UDP 27900), NAS acctcreate + login (with challenge), GameSpy login (TCP
29900, proof checked), SVCLOC, list (no count), contents.

  python3 -I Tools/e2e_client.py --ip 192.168.1.20 --dns-port 5353 --http-port 8080 \
      --game IPGF=<file armed for it> --game IREF=<file armed for it> [--reference <NDS-mystery-gift>/server] \
      [--gs-avail-port 27900 --gpcm-port 29900] [--profile IREF=<expected profile id>]

For a .myg/.pcd/.wc4 the served file must be the .myg byte for byte. For a .pgf/.wc5 it must be the 720-byte DLS1
file: the reference's build_wc5full (when --reference is given), else the card with the date cleared + a valid CRC.
Gen 5 is asked the way AltWFC expects (gamecd IRAO, rhgamecd = the game, attr1 MYSTERY_<lang>).
TLS is not involved: NAS and DLS1 go to the HTTP port, which answers them like v1 did.
"""

import argparse
import base64
import binascii
import hashlib
import socket
import struct
import sys

ok = True


def check(cond, what):
    global ok
    print(("PASS " if cond else "FAIL ") + what)
    ok = ok and cond


def nb64(s):
    return base64.b64encode(s.encode("latin-1")).decode().replace("+", ".").replace("/", "-").replace("=", "*")


def un_nb64(s):
    s = s.replace(".", "+").replace("-", "/").replace("*", "=")
    return base64.b64decode(s + "=" * (-len(s) % 4)).decode("latin-1")


def http(ip, port, method, path, fields=None):
    body = "&".join(f"{k}={nb64(v)}" for k, v in (fields or [])).encode()
    req = f"{method} {path} HTTP/1.0\r\nHost: nintendowifi.net\r\nContent-Length: {len(body)}\r\n\r\n".encode() + body
    with socket.create_connection((ip, port), timeout=5) as s:
        s.sendall(req)
        out = b""
        while chunk := s.recv(65536):  # HTTP/1.0: the server closes after the answer
            out += chunk
    head, _, payload = out.partition(b"\r\n\r\n")
    return head.decode("latin-1"), payload


def dns_query(name, qtype=1, qclass=1, txid=0x4242):
    q = struct.pack(">HHHHHH", txid, 0x0100, 1, 0, 0, 0)
    for part in [p for p in name.split(".") if p]:
        q += bytes([len(part)]) + part.encode()
    return q + b"\x00" + struct.pack(">HH", qtype, qclass)


def dns_udp(ip, port, q):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(3)
    s.sendto(q, (ip, port))
    return s.recvfrom(4096)[0]


def dns_tcp(ip, port, q):
    with socket.create_connection((ip, port), timeout=3) as s:
        s.sendall(struct.pack(">H", len(q)) + q)
        n = struct.unpack(">H", s.recv(2))[0]
        data = b""
        while len(data) < n:
            data += s.recv(n - len(data))
        return data


def md5(s):
    return hashlib.md5(s.encode("latin-1")).hexdigest()


def gs_hash(nas_challenge, token, first, second):
    h = md5(nas_challenge)
    return md5(h + " " * 0x30 + token + first + second + h)


def gpcm_read(s):
    out = b""
    while not out.endswith(b"\\final\\"):
        chunk = s.recv(4096)
        if not chunk:
            break
        out += chunk
    parts = out.decode("latin-1")[:-len("\\final\\")].split("\\")[1:]
    return dict(zip(parts[0::2], parts[1::2]))


def expected_payload(path, code, reference):
    data = open(path, "rb").read()
    ext = path.lower().rsplit(".", 1)[-1]
    if ext == "myg":
        return data
    if ext in ("pcd", "wc4"):
        return data[0x104:0x154] + data
    if ext in ("pgf", "wc5"):
        lang = {"J": "ja", "O": "en", "E": "en", "F": "fr", "D": "de", "I": "it", "S": "es", "K": "ko"}[code[3]]
        if reference:
            sys.path.insert(0, reference)
            from mg import formats  # the Python reference (NDS-mystery-gift, branch v2-server)
            p = formats.parse(path, data)
            return formats.build_wc5full(data, p.games, lang)
        return None
    return data


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ip", required=True)
    ap.add_argument("--dns-port", type=int, default=53)
    ap.add_argument("--http-port", type=int, default=80)
    ap.add_argument("--game", action="append", default=[], help="CODE=file armed for that code")
    ap.add_argument("--reference", help="path to NDS-mystery-gift/server (Python reference) for Gen 5 payloads")
    ap.add_argument("--gs-avail-port", type=int, default=27900)
    ap.add_argument("--gpcm-port", type=int, default=29900)
    ap.add_argument("--profile", action="append", default=[], help="CODE=profile id the GameSpy login must return")
    a = ap.parse_args()
    ip_bytes = socket.inet_aton(a.ip)

    # DNS
    for name in ("conntest.nintendowifi.net", "nas.nintendowifi.net", "dls1.nintendowifi.net"):
        r = dns_udp(a.ip, a.dns_port, dns_query(name))
        check(r[2:4] == b"\x81\x80" and r.endswith(ip_bytes), f"DNS/UDP {name} -> {a.ip}")
    r = dns_udp(a.ip, a.dns_port, dns_query("", 0, 256))
    check(r[2:4] == b"\x81\x80" and r[8:10] == b"\x00\x01", "DNS/UDP root query type 0 class 256 -> NOERROR + SOA")
    r = dns_tcp(a.ip, a.dns_port, dns_query("nas.nintendowifi.net"))
    check(r.endswith(ip_bytes), "DNS/TCP nas.nintendowifi.net")
    r = dns_udp(a.ip, a.dns_port, dns_query("example.com"))
    check(r[3] & 0x0F == 3, "DNS/UDP example.com -> NXDOMAIN")

    # conntest
    head, body = http(a.ip, a.http_port, "GET", "/")
    check(head.startswith("HTTP/1.0 200 OK") and "X-Organization: Nintendo" in head and body == b"ok", "conntest GET / -> ok")

    for spec in a.game:
        code, path = spec.split("=", 1)
        gen5 = code[:3] in ("IRB", "IRA", "IRE", "IRD")
        letter = {"D": "G"}.get(code[3], code[3] if code[3] != "O" else "E")
        ident = [("gamecd", "IRAO"), ("rhgamecd", code), ("attr1", f"MYSTERY_{letter}")] if gen5 else [("gamecd", code)]
        print(f"--- {code} ({path.rsplit('/', 1)[-1]})")
        userid, gsbrcd = "6295690606888", "IRAJ2a5qhqt"
        if gen5:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.settimeout(3)
            s.sendto(b"\x09\0\0\0\0syachi2ds\0", (a.ip, a.gs_avail_port))
            check(s.recvfrom(64)[0] == b"\xfe\xfd\x09\0\0\0\0", "GameSpy check (UDP) -> available")
            head, body = http(a.ip, a.http_port, "POST", "/ac", [("action", "acctcreate"), ("userid", userid), ("gamecd", code)])
            fields = dict(kv.split("=", 1) for kv in body.decode().split("&"))
            check(un_nb64(fields["returncd"]) == "002" and un_nb64(fields["userid"]) == userid, "NAS acctcreate -> returncd 002 + same userid")
        head, body = http(a.ip, a.http_port, "POST", "/ac", [("action", "login"), ("gsbrcd", gsbrcd), ("userid", userid), ("gamecd", code)])
        fields = dict(kv.split("=", 1) for kv in body.decode().split("&"))
        check(un_nb64(fields["returncd"]) == "001" and un_nb64(fields["locator"]) == "dls1.nintendowifi.net"
              and len(un_nb64(fields.get("challenge", ""))) == 8, "NAS login -> returncd 001 with a challenge")
        if gen5:
            token, nas_chal = un_nb64(fields["token"]), un_nb64(fields["challenge"])
            with socket.create_connection((a.ip, a.gpcm_port), timeout=5) as g:
                lc1 = gpcm_read(g)
                client = "c" * 32
                g.sendall(("\\login\\\\challenge\\" + client + "\\authtoken\\" + token + "\\partnerid\\11\\response\\"
                           + gs_hash(nas_chal, token, client, lc1["challenge"]) + "\\gamename\\syachi2ds\\id\\1\\final\\").encode())
                lc2 = gpcm_read(g)
                check(lc2.get("lc") == "2" and lc2.get("proof") == gs_hash(nas_chal, token, lc1["challenge"], client),
                      f"GameSpy login (TCP) -> proof ok, profile {lc2.get('profileid')}")
                want = dict(p.split("=", 1) for p in a.profile).get(code)
                if want:
                    check(lc2.get("profileid") == want, f"GameSpy profile id = {want} (as expected)")
                g.sendall(b"\\logout\\\\final\\")
        head, body = http(a.ip, a.http_port, "POST", "/ac", [("action", "SVCLOC"), ("svc", "9000"), ("gamecd", code)])
        fields = dict(kv.split("=", 1) for kv in body.decode().split("&"))
        check(un_nb64(fields["returncd"]) == "007" and un_nb64(fields["svchost"]) == "dls1.nintendowifi.net", "NAS SVCLOC -> returncd 007")
        if not gen5:  # Gen 5 never asks count (observed)
            head, body = http(a.ip, a.http_port, "POST", "/download", [("action", "count")] + ident)
            check(body == b"1", f"DLS1 count -> {body!r}")
        head, body = http(a.ip, a.http_port, "POST", "/download", [("action", "list")] + ident)
        line = body.decode()
        name = line.split("\t")[0]
        check(line.endswith("\r\n") and len(line.split("\t")) == 6, f"DLS1 list -> {line!r}")
        head, payload = http(a.ip, a.http_port, "POST", "/download", [("action", "contents"), ("contents", name)] + ident)
        check("Content-Type: application/x-dsdl" in head, "DLS1 contents is application/x-dsdl")
        want = expected_payload(path, code, a.reference)
        if want is not None:
            check(payload == want, f"DLS1 contents = expected file byte for byte ({len(payload)} bytes, sha1 {binascii.hexlify(__import__('hashlib').sha1(payload).digest()[:6]).decode()})")
        else:
            pgf = bytearray(open(path, "rb").read())
            pgf[0xAC:0xB0] = b"\0\0\0\0"
            check(len(payload) == 720 and payload[:204] == bytes(pgf), "DLS1 contents = the card + distribution data (720 bytes)")
        if gen5:
            crc = binascii.crc_hqx(payload[:0x2CE], 0xFFFF)
            check(struct.unpack_from("<H", payload, 0x2CE)[0] == crc, "Gen 5 file CRC-16 valid")
        # Only the listed name is served; another code gets nothing.
        head, payload = http(a.ip, a.http_port, "POST", "/download", [("action", "contents"), ("contents", "../" + name)] + ident)
        check(head.startswith("HTTP/1.0 404"), "DLS1 contents with another name -> 404")
    head, body = http(a.ip, a.http_port, "POST", "/download", [("action", "count"), ("gamecd", "ADAJ")])
    check(body == b"0", "DLS1 count for a code with nothing chosen (ADAJ) -> 0")
    print("ALL PASS" if ok else "SOME CHECKS FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
