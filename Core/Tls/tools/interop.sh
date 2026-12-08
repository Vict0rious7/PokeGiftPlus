#!/usr/bin/env bash
# Interop check of Core/Tls against a real SSL 3.0 client: the patched OpenSSL 1.1.1w of the v1 Docker stack
# (NDS-mystery-gift/nginx/Dockerfile, builder stage), with server credentials made from YOUR Wii p12.
#
#   Core/Tls/tools/interop.sh <WII_NWC_1_CERT.p12> [password]
#
# Environment (all optional):
#   OPENSSL111   path to an already built patched openssl 1.1.1w binary (otherwise built once, natively, into
#                ${XDG_CACHE_HOME:-~/.cache}/pokegiftplus/openssl-1.1.1w; needs curl, make, a C compiler)
#   TLSPROBE     path to a built tlsprobe (otherwise Core/Tls is built into a temporary directory)
#   REF_OPENSSL  OpenSSL 3+ used to rebuild the make-certs.sh certificate for the field comparison (default: openssl)
#
# Credentials go to a private temporary directory that is deleted on exit; nothing is written into the repository.
# macOS and Linux.
set -euo pipefail

P12="${1:?usage: interop.sh <WII_NWC_1_CERT.p12> [password]}"
PASS="${2:-alpine}"
[ -f "$P12" ] || { echo "no such file: $P12"; exit 2; }
P12="$(cd "$(dirname "$P12")" && pwd)/$(basename "$P12")"
HERE="$(cd "$(dirname "$0")/.." && pwd)"     # Core/Tls
WORK="$(mktemp -d "${TMPDIR:-/tmp}/pgp-interop.XXXXXX")"
chmod 700 "$WORK"
SERVER_PID=""
cleanup() {
    [ -n "$SERVER_PID" ] && kill "$SERVER_PID" 2>/dev/null || true
    rm -rf "$WORK"
}
trap cleanup EXIT

PASSES=0
pass() { PASSES=$((PASSES + 1)); echo "  PASS  $*"; }
fail() { echo "  FAIL  $*"; echo "----- details -----"; cat "${2:-/dev/null}" 2>/dev/null | tail -40; exit 1; }
expect() {  # expect <file> <extended regex> <description>
    grep -Eq -- "$2" "$1" && pass "$3" || fail "$3 (no match for: $2)" "$1"
}

# ---- 1. Patched OpenSSL 1.1.1w ---------------------------------------------------------------------------------
build_openssl() {
    local cache="${XDG_CACHE_HOME:-$HOME/.cache}/pokegiftplus/openssl-1.1.1w"
    if [ -x "$cache/install/bin/openssl" ]; then echo "$cache/install/bin/openssl"; return; fi
    echo "Building patched OpenSSL 1.1.1w into $cache (once)..." >&2
    mkdir -p "$cache"
    (
        cd "$cache"
        [ -f openssl-1.1.1w.tar.gz ] || curl -sSfL -o openssl-1.1.1w.tar.gz https://www.openssl.org/source/openssl-1.1.1w.tar.gz
        echo "cf3098950cb4d853ad95c0841f1f9c6d3dc102dccfcacd521d93925208b76ac8  openssl-1.1.1w.tar.gz" | shasum -a 256 -c - >&2
        rm -rf openssl-1.1.1w && tar xzf openssl-1.1.1w.tar.gz && cd openssl-1.1.1w
        local target=""
        case "$(uname -s)-$(uname -m)" in
            Darwin-arm64) target=darwin64-arm64-cc ;;
            Darwin-x86_64) target=darwin64-x86_64-cc ;;
        esac
        if [ -n "$target" ]; then
            ./Configure "$target" enable-ssl3 enable-ssl3-method enable-weak-ssl-ciphers -DOPENSSL_TLS_SECURITY_LEVEL=0 \
                no-shared --prefix="$cache/install" --openssldir="$cache/install" >/dev/null
        else
            ./config enable-ssl3 enable-ssl3-method enable-weak-ssl-ciphers -DOPENSSL_TLS_SECURITY_LEVEL=0 \
                no-shared --prefix="$cache/install" --openssldir="$cache/install" >/dev/null
        fi
        # The five patches of NDS-mystery-gift/nginx/Dockerfile (portable sed: write to a temp file).
        local f=ssl/statem/statem_lib.c
        sed -e 's/if (ssl_get_min_max_version(s, \&ver_min, \&ver_max, NULL) != 0)/if (0)/' \
            -e 's/} else if (ver_max >= c->min_tls \&\& ver_max <= c->max_tls) {/} else if (1) {/' \
            -e 's/if (client_version <= SSL3_VERSION)/if (0) \/\* patched for NDS SSLv3 support \*\//' \
            -e 's/if ((s->options \& method->mask) != 0)/if (method->version != SSL3_VERSION \&\& (s->options \& method->mask) != 0)/' \
            -e 's/ssl_security(s, SSL_SECOP_VERSION, 0, version, NULL) == 0/ssl_security(s, SSL_SECOP_VERSION, 0, version, NULL) == 0 \&\& version != SSL3_VERSION/' \
            "$f" > "$f.patched" && mv "$f.patched" "$f"
        [ "$(grep -c 'version != SSL3_VERSION\|patched for NDS\|else if (1)' "$f")" -ge 4 ] || { echo "patches did not apply" >&2; exit 1; }
        make -j"$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)" >/dev/null 2>&1 && make install_sw >/dev/null 2>&1
    )
    echo "$cache/install/bin/openssl"
}
OSSL="${OPENSSL111:-$(build_openssl)}"
REF="${REF_OPENSSL:-openssl}"

# ---- 2. tlsprobe ----------------------------------------------------------------------------------------------
if [ -z "${TLSPROBE:-}" ]; then
    echo "Building tlsprobe..."
    cmake -S "$HERE" -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release >/dev/null
    cmake --build "$WORK/build" --target tlsprobe >/dev/null
    TLSPROBE="$WORK/build/tools/tlsprobe"
fi

echo "== Client: $("$OSSL" version)  (patched, SSLv3 + RC4 enabled)"
echo "== Server: Core/Tls via $(basename "$TLSPROBE")"
echo

# ---- 3. Credentials from the real p12 -------------------------------------------------------------------------
echo "1. Server credentials from $(basename "$P12")"
"$TLSPROBE" make-creds --p12 "$P12" --password "$PASS" --out "$WORK" > "$WORK/creds.log" 2>&1 || fail "make-creds" "$WORK/creds.log"
sed 's/^/        /' "$WORK/creds.log" | sed "s#$WORK#<tmp>#g"
awk '/BEGIN/{n++} n==1' "$WORK/server-chain.pem" > "$WORK/c0.pem"
awk '/BEGIN/{n++} n==2' "$WORK/server-chain.pem" > "$WORK/c1.pem"
[ "$(grep -c 'BEGIN CERTIFICATE' "$WORK/server-chain.pem")" = 2 ] && pass "chain has 2 certificates" || fail "chain size"
"$OSSL" pkcs12 -in "$P12" -passin "pass:$PASS" -clcerts -nokeys 2>/dev/null | "$OSSL" x509 -outform DER > "$WORK/wii-by-openssl.der"
"$OSSL" x509 -in "$WORK/c1.pem" -outform DER > "$WORK/c1.der"
cmp -s "$WORK/wii-by-openssl.der" "$WORK/c1.der" && pass "chain[1] = the p12's certificate as OpenSSL 1.1.1w reads it, byte for byte" || fail "chain[1] differs from the p12 certificate"
"$OSSL" x509 -in "$WORK/c0.pem" -noout -subject -issuer -serial -dates -ext subjectKeyIdentifier,authorityKeyIdentifier 2>/dev/null \
    | grep -v "^X509v3" | sed 's/^ */        /'
"$OSSL" x509 -in "$WORK/c0.pem" -noout -text > "$WORK/c0.txt"
expect "$WORK/c0.txt" "Version: 3 \(0x2\)" "server cert is X.509 v3"
expect "$WORK/c0.txt" "Signature Algorithm: sha1WithRSAEncryption" "signed with SHA-1/RSA"
expect "$WORK/c0.txt" "Subject: CN ?= ?\*\.\*\.\*" "subject CN=*.*.*"
expect "$WORK/c0.txt" "Public-Key: \(1024 bit\)" "1024-bit RSA key"
[ "$("$OSSL" x509 -in "$WORK/c0.pem" -noout -issuer | sed 's/^issuer=//')" = "$("$OSSL" x509 -in "$WORK/c1.pem" -noout -subject | sed 's/^subject=//')" ] \
    && pass "issuer = Wii certificate subject" || fail "issuer differs from the Wii subject"
"$OSSL" asn1parse -in "$WORK/c0.pem" -strparse 4 -noout -out "$WORK/tbs.der" >/dev/null
off=$("$OSSL" asn1parse -in "$WORK/c0.pem" | tail -1 | cut -d: -f1 | tr -d ' ')
"$OSSL" asn1parse -in "$WORK/c0.pem" -strparse "$off" -noout -out "$WORK/sig.bin" >/dev/null 2>&1
"$OSSL" x509 -in "$WORK/c1.pem" -noout -pubkey > "$WORK/wii-pub.pem"
"$OSSL" dgst -sha1 -verify "$WORK/wii-pub.pem" -signature "$WORK/sig.bin" "$WORK/tbs.der" > "$WORK/sig.log" 2>&1
expect "$WORK/sig.log" "Verified OK" "signature verifies with the Wii certificate's key"
[ "$("$OSSL" x509 -in "$WORK/c0.pem" -noout -modulus)" = "$("$OSSL" rsa -in "$WORK/server.key" -noout -modulus 2>/dev/null)" ] \
    && pass "server.key matches the server certificate" || fail "server key mismatch"

# Same layout as certs/make-certs.sh (openssl req + x509 -req -sha1 -days 3650, OpenSSL 3): rebuild one and compare
# the ASN.1 structure with values that must differ (serial, dates, key, key ids, signature) masked.
if "$REF" version 2>/dev/null | grep -Eq "^OpenSSL [3-9]"; then
    ( cd "$WORK"
      "$REF" pkcs12 -legacy -in "$P12" -passin "pass:$PASS" -clcerts -nokeys 2>/dev/null | "$REF" x509 -out ref-nwc.crt
      "$REF" pkcs12 -legacy -in "$P12" -passin "pass:$PASS" -nocerts -nodes 2>/dev/null | "$REF" rsa -out ref-nwc.key 2>/dev/null
      "$REF" genrsa -out ref-server.key 1024 2>/dev/null
      "$REF" req -new -key ref-server.key -out ref-server.csr -subj "/CN=*.*.*"
      "$REF" x509 -req -in ref-server.csr -CA ref-nwc.crt -CAkey ref-nwc.key -CAcreateserial -out ref-server.crt -days 3650 -sha1 2>/dev/null )
    mask() { "$REF" asn1parse -in "$1" -i | sed -E 's/^ *[0-9]+://; s/(INTEGER|UTCTIME|HEX DUMP\]) *:.*/\1:<value>/'; }
    if diff <(mask "$WORK/ref-server.crt") <(mask "$WORK/c0.pem") > "$WORK/layout.diff"; then
        pass "same ASN.1 layout as make-certs.sh with $("$REF" version | cut -d' ' -f1-2) (values masked)"
    else
        fail "layout differs from make-certs.sh" "$WORK/layout.diff"
    fi
else
    echo "  SKIP  make-certs.sh layout comparison (needs OpenSSL 3+ as REF_OPENSSL)"
fi
echo

# ---- 4. Handshakes -------------------------------------------------------------------------------------------
PORT=$(( 40000 + RANDOM % 20000 ))
start_server() {  # start_server <mode> <count> <log>
    "$TLSPROBE" serve --chain "$WORK/server-chain.pem" --key "$WORK/server.key" --port "$PORT" --mode "$1" --count "$2" > "$3" 2>&1 &
    SERVER_PID=$!
    for _ in $(seq 1 50); do grep -q listening "$3" 2>/dev/null && return; sleep 0.1; done
    fail "tlsprobe did not start" "$3"
}
wait_server() { wait "$SERVER_PID" 2>/dev/null || true; SERVER_PID=""; }

n=2
for CIPHER in RC4-SHA RC4-MD5; do
    echo "$n. s_client -ssl3 -cipher $CIPHER: HTTP/1.0 request, server answers and closes"
    start_server http 1 "$WORK/srv-$CIPHER.log"
    printf 'GET /download?action=count HTTP/1.0\r\nHost: dls1.nintendowifi.net\r\n\r\n' \
        | "$OSSL" s_client -connect "127.0.0.1:$PORT" -ssl3 -cipher "$CIPHER" -showcerts -ign_eof > "$WORK/cli-$CIPHER.log" 2>&1 || true
    wait_server
    expect "$WORK/cli-$CIPHER.log" "Protocol *: SSLv3" "client negotiated SSLv3"
    expect "$WORK/cli-$CIPHER.log" "Cipher *: $CIPHER" "client cipher $CIPHER"
    expect "$WORK/cli-$CIPHER.log" "^ ?0 s: ?CN ?= ?\*\.\*\.\*" "client saw chain[0] = CN=*.*.*"
    wii_cn=$("$OSSL" x509 -in "$WORK/c1.pem" -noout -subject | sed -E 's/.*CN ?= ?([^,/]*).*/\1/')
    expect "$WORK/cli-$CIPHER.log" "^ ?1 s:.*CN ?= ?$wii_cn" "client saw chain[1] = $wii_cn"
    expect "$WORK/cli-$CIPHER.log" "PokeGiftPlus tlsprobe: hello DS" "client received the HTTP response (server -> client data)"
    expect "$WORK/srv-$CIPHER.log" "handshake done: SSLv3 $CIPHER" "server handshake SSLv3 $CIPHER"
    expect "$WORK/srv-$CIPHER.log" "received [0-9]+ bytes: \"GET /download\?action=count" "server received the request (client -> server data)"
    sed 's/^/        server| /' "$WORK/srv-$CIPHER.log"
    n=$((n + 1))

    echo "$n. s_client -ssl3 -cipher $CIPHER: echo, then the client is killed (TCP closes, no close_notify)"
    start_server echo 1 "$WORK/echo-$CIPHER.log"
    ( printf 'ping from s_client\n'; sleep 3 ) | "$OSSL" s_client -connect "127.0.0.1:$PORT" -ssl3 -cipher "$CIPHER" -ign_eof -quiet > "$WORK/echocli-$CIPHER.log" 2>&1 &
    CLI=$!
    for _ in $(seq 1 30); do grep -q "echo: ping" "$WORK/echocli-$CIPHER.log" 2>/dev/null && break; sleep 0.1; done
    kill -9 "$CLI" 2>/dev/null || true
    wait "$CLI" 2>/dev/null || true
    wait_server
    expect "$WORK/echocli-$CIPHER.log" "^echo: ping from s_client" "client received its echo"
    expect "$WORK/echo-$CIPHER.log" "0 alert records \(no close_notify: clean anyway\); session ok" "server: no close_notify from the client, session clean"
    sed 's/^/        server| /' "$WORK/echo-$CIPHER.log"
    n=$((n + 1))
done

echo "$n. Clients the server must refuse with a clear error"
start_server echo 3 "$WORK/neg.log"
"$OSSL" s_client -connect "127.0.0.1:$PORT" -cipher 'RC4-SHA:@SECLEVEL=0' < /dev/null > "$WORK/neg1.log" 2>&1 || true
"$OSSL" s_client -connect "127.0.0.1:$PORT" -tls1 -cipher 'RC4-SHA:@SECLEVEL=0' < /dev/null > "$WORK/neg2.log" 2>&1 || true
"$OSSL" s_client -connect "127.0.0.1:$PORT" -ssl3 -cipher AES128-SHA < /dev/null > "$WORK/neg3.log" 2>&1 || true
wait_server
expect "$WORK/neg1.log" "Protocol *: SSLv3" "client offering TLS 1.2 + RC4 is negotiated down to SSLv3"
expect "$WORK/neg.log" "\[conn 2\] FAILED: client aborted with alert protocol_version \(70\): it refuses SSL 3.0" "TLS 1.0-only client: clear error"
expect "$WORK/neg.log" "\[conn 3\] FAILED: client offered no RC4 cipher" "SSLv3 client without RC4: clear error"
sed 's/^/        server| /' "$WORK/neg.log"
echo
echo "interop OK: $PASSES checks passed"
