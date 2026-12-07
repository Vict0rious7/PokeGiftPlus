// SSL 3.0 server, sans-IO, on Mbed TLS 2.28. The caller moves bytes between the socket and feed()/takeOutgoing().
#include "TlsInternal.hpp"

#include <mbedtls/pk.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <mbedtls/x509_crt.h>

#include <cstring>

namespace Tls {

using namespace detail;

namespace {

// The DS reads a small HTTP request and gets a small answer; anything near this is a runaway peer.
constexpr std::size_t kMaxBufferedPlaintext = 4u << 20;

const char* alertName(int a)
{
    switch (a) {
    case 0: return "close_notify";
    case 10: return "unexpected_message";
    case 20: return "bad_record_mac";
    case 21: return "decryption_failed";
    case 22: return "record_overflow";
    case 30: return "decompression_failure";
    case 40: return "handshake_failure";
    case 41: return "no_certificate";
    case 42: return "bad_certificate";
    case 43: return "unsupported_certificate";
    case 44: return "certificate_revoked";
    case 45: return "certificate_expired";
    case 46: return "certificate_unknown";
    case 47: return "illegal_parameter";
    case 48: return "unknown_ca";
    case 49: return "access_denied";
    case 50: return "decode_error";
    case 51: return "decrypt_error";
    case 70: return "protocol_version";
    case 71: return "insufficient_security";
    case 80: return "internal_error";
    case 86: return "inappropriate_fallback";
    case 90: return "user_canceled";
    case 100: return "no_renegotiation";
    default: return "unknown";
    }
}

// A plaintext alert record (any 3.x version) in what the client sent during the handshake: -1 if none.
// mbedtls refuses e.g. a TLS 1.0 client's protocol_version alert as a bad record once it has chosen SSL 3.0.
int plaintextAlert(const Bytes& raw)
{
    std::size_t off = 0;
    while (off + 5 <= raw.size()) {
        const std::size_t len = static_cast<std::size_t>(raw[off + 3] << 8 | raw[off + 4]);
        if (raw[off + 1] != 3 || off + 5 + len > raw.size())
            return -1;
        if (raw[off] == 21 && len == 2)
            return raw[off + 6];
        if (raw[off] == 20)
            return -1;  // ChangeCipherSpec: what follows is encrypted
        off += 5 + len;
    }
    return -1;
}

std::string describeAlert(int a, bool handshakeDone)
{
    std::string s = "client aborted with alert " + std::string(alertName(a)) + " (" + std::to_string(a) + ")";
    if (a == 42 || a == 43 || a == 46 || a == 48)
        s += ": it rejected our certificate (for a DS, check the Wii certificate the server certificate is signed with)";
    else if (a == 70)
        s += ": it refuses SSL 3.0";
    else if (a == 40 && !handshakeDone)
        s += ": no common cipher or protocol";
    return s;
}

std::string describe(int ret, const mbedtls_ssl_context& ssl, bool handshakeDone)
{
    std::string s;
    switch (ret) {
    case MBEDTLS_ERR_SSL_NO_CIPHER_CHOSEN:
        s = "client offered no RC4 cipher (this server only speaks SSL 3.0 with RC4-SHA or RC4-MD5, like the DS)";
        break;
    case MBEDTLS_ERR_SSL_BAD_HS_PROTOCOL_VERSION:
        s = "client does not accept SSL 3.0";
        break;
    case MBEDTLS_ERR_SSL_BAD_HS_CLIENT_HELLO:
        s = "malformed ClientHello";
        break;
    case MBEDTLS_ERR_SSL_INVALID_RECORD:
        s = handshakeDone ? "malformed record from client" : "client did not start an SSL handshake (malformed record)";
        break;
    case MBEDTLS_ERR_SSL_INVALID_MAC:
        s = "a record from the client failed its integrity check (corrupted data)";
        break;
    case MBEDTLS_ERR_SSL_BAD_HS_CLIENT_KEY_EXCHANGE:
    case MBEDTLS_ERR_SSL_BAD_HS_CLIENT_KEY_EXCHANGE_RP:
    case MBEDTLS_ERR_SSL_BAD_HS_CLIENT_KEY_EXCHANGE_CS:
        s = "malformed ClientKeyExchange";
        break;
    case MBEDTLS_ERR_SSL_BAD_HS_FINISHED:
        s = "the client's Finished message did not verify (keys do not match)";
        break;
    case MBEDTLS_ERR_SSL_UNEXPECTED_MESSAGE:
        s = "unexpected message from client";
        break;
    case MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE:
        s = describeAlert(ssl.in_msg ? ssl.in_msg[1] : -1, handshakeDone);
        break;
    case MBEDTLS_ERR_SSL_ALLOC_FAILED:
        s = "out of memory";
        break;
    default:
        s = handshakeDone ? "SSL error" : "SSL handshake failed";
        break;
    }
    return s + " [mbedtls " + mbedtlsText(ret) + "]";
}

bool looksLikePlainHttp(const Bytes& in)
{
    static const char* verbs[] = {"GET ", "POST", "HEAD", "PUT ", "CONN"};
    if (in.size() < 4)
        return false;
    for (const char* v : verbs)
        if (std::memcmp(in.data(), v, 4) == 0)
            return true;
    return false;
}

}  // namespace

// ---- ServerContext ---------------------------------------------------------------------------------

struct ServerContext::Impl {
    mbedtls_ssl_config conf;
    mbedtls_x509_crt chain;
    mbedtls_pk_context key;
    int ciphersuites[3] = {MBEDTLS_TLS_RSA_WITH_RC4_128_SHA, MBEDTLS_TLS_RSA_WITH_RC4_128_MD5, 0};

    Impl()
    {
        mbedtls_ssl_config_init(&conf);
        mbedtls_x509_crt_init(&chain);
        mbedtls_pk_init(&key);
    }
    ~Impl()
    {
        mbedtls_ssl_config_free(&conf);
        mbedtls_x509_crt_free(&chain);
        mbedtls_pk_free(&key);
    }
};

ServerContext::ServerContext() : impl_(std::make_unique<Impl>()) {}
ServerContext::~ServerContext() = default;

std::unique_ptr<ServerContext> ServerContext::create(const ServerCreds& creds, std::string& error)
{
    ensureThreading();
    error.clear();
    std::unique_ptr<ServerContext> ctx(new ServerContext);
    Impl& d = *ctx->impl_;

    int ret = mbedtls_x509_crt_parse(&d.chain, reinterpret_cast<const unsigned char*>(creds.chainPem.c_str()),
                                     creds.chainPem.size() + 1);
    if (ret != 0) {
        error = "cannot read the server certificate chain: " + mbedtlsText(ret);
        return nullptr;
    }
    ret = mbedtls_pk_parse_key(&d.key, reinterpret_cast<const unsigned char*>(creds.keyPem.c_str()),
                               creds.keyPem.size() + 1, nullptr, 0);
    if (ret != 0) {
        error = "cannot read the server key: " + mbedtlsText(ret);
        return nullptr;
    }
    if (mbedtls_pk_get_type(&d.key) != MBEDTLS_PK_RSA) {
        error = "the server key is not RSA (SSL 3.0 RC4 suites need RSA key exchange)";
        return nullptr;
    }
    if (mbedtls_pk_check_pair(&d.chain.pk, &d.key) != 0) {
        error = "the server key does not match the first certificate of the chain";
        return nullptr;
    }

    ret = mbedtls_ssl_config_defaults(&d.conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret != 0) {
        error = "cannot set up SSL: " + mbedtlsText(ret);
        return nullptr;
    }
    mbedtls_ssl_conf_rng(&d.conf, osRandom, nullptr);
    // SSL 3.0 only. A client offering TLS 1.x gets an SSL 3.0 ServerHello, which is what the DS needs.
    mbedtls_ssl_conf_min_version(&d.conf, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_0);
    mbedtls_ssl_conf_max_version(&d.conf, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_0);
    mbedtls_ssl_conf_arc4_support(&d.conf, MBEDTLS_SSL_ARC4_ENABLED);
    mbedtls_ssl_conf_ciphersuites(&d.conf, d.ciphersuites);
    mbedtls_ssl_conf_authmode(&d.conf, MBEDTLS_SSL_VERIFY_NONE);
    ret = mbedtls_ssl_conf_own_cert(&d.conf, &d.chain, &d.key);  // sends the whole chain: server + Wii
    if (ret != 0) {
        error = "cannot use the server certificate: " + mbedtlsText(ret);
        return nullptr;
    }
    return ctx;
}

// ---- ServerSession ---------------------------------------------------------------------------------

struct ServerSession::Impl {
    mbedtls_ssl_context ssl;
    Bytes in;              // received, not yet consumed by mbedtls
    std::size_t inPos = 0;
    Bytes out;             // to write to the socket
    Bytes plain;           // decrypted application data
    Bytes pendingSend;     // send() before the handshake finished
    Bytes handshakeRaw;    // raw bytes received before the handshake finished (for error messages)
    bool hsDone = false;
    bool failed = false;
    bool closed = false;   // close() called or peer sent close_notify: further input is ignored
    std::string error;
    std::string cipher;

    static int bioSend(void* p, const unsigned char* buf, std::size_t len)
    {
        auto* self = static_cast<Impl*>(p);
        self->out.insert(self->out.end(), buf, buf + len);
        return static_cast<int>(len);
    }

    static int bioRecv(void* p, unsigned char* buf, std::size_t len)
    {
        auto* self = static_cast<Impl*>(p);
        const std::size_t avail = self->in.size() - self->inPos;
        if (avail == 0)
            return MBEDTLS_ERR_SSL_WANT_READ;
        const std::size_t n = len < avail ? len : avail;
        std::memcpy(buf, self->in.data() + self->inPos, n);
        self->inPos += n;
        return static_cast<int>(n);
    }

    void fail(int ret)
    {
        failed = true;
        error = describe(ret, ssl, hsDone);
    }

    void fail(std::string why)
    {
        failed = true;
        error = std::move(why);
    }

    bool writeAll(const std::uint8_t* data, std::size_t size)
    {
        std::size_t off = 0;
        while (off < size) {
            const int ret = mbedtls_ssl_write(&ssl, data + off, size - off);  // at most one record per call
            if (ret <= 0) {
                fail(ret);
                return false;
            }
            off += static_cast<std::size_t>(ret);
        }
        return true;
    }

    bool drive()
    {
        if (!hsDone) {
            const int ret = mbedtls_ssl_handshake(&ssl);
            if (ret == MBEDTLS_ERR_SSL_WANT_READ)
                return true;
            if (ret != 0) {
                const int alert = plaintextAlert(handshakeRaw);
                if (looksLikePlainHttp(handshakeRaw))
                    fail("client sent plain HTTP to the HTTPS port, not SSL");
                else if (alert >= 0 && ret != MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE)
                    fail(describeAlert(alert, false) + " [mbedtls " + mbedtlsText(ret) + "]");
                else
                    fail(ret);
                return false;
            }
            hsDone = true;
            const std::string suite = mbedtls_ssl_get_ciphersuite(&ssl);
            cipher = std::string(std::strcmp(mbedtls_ssl_get_version(&ssl), "SSLv3.0") == 0 ? "SSLv3" : mbedtls_ssl_get_version(&ssl))
                     + (suite.find("RC4-128-SHA") != std::string::npos   ? " RC4-SHA"
                        : suite.find("RC4-128-MD5") != std::string::npos ? " RC4-MD5"
                                                                          : " " + suite);
            if (!pendingSend.empty()) {
                Bytes p;
                p.swap(pendingSend);
                if (!writeAll(p.data(), p.size()))
                    return false;
            }
        }
        unsigned char buf[4096];
        for (;;) {
            const int ret = mbedtls_ssl_read(&ssl, buf, sizeof buf);
            if (ret > 0) {
                plain.insert(plain.end(), buf, buf + ret);
                if (plain.size() > kMaxBufferedPlaintext) {
                    fail("client sent more data than the server reads (over 4 MiB unread)");
                    return false;
                }
                continue;
            }
            if (ret == MBEDTLS_ERR_SSL_WANT_READ)
                return true;
            if (ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || ret == 0) {
                closed = true;  // a polite client; the DS never does this
                return true;
            }
            fail(ret);
            return false;
        }
    }
};

ServerSession::ServerSession(const ServerContext& ctx) : impl_(std::make_unique<Impl>())
{
    mbedtls_ssl_init(&impl_->ssl);
    const int ret = mbedtls_ssl_setup(&impl_->ssl, &ctx.impl_->conf);
    if (ret != 0) {
        impl_->fail(ret);
        return;
    }
    mbedtls_ssl_set_bio(&impl_->ssl, impl_.get(), Impl::bioSend, Impl::bioRecv, nullptr);
}

ServerSession::~ServerSession()
{
    mbedtls_ssl_free(&impl_->ssl);
}

bool ServerSession::feed(const std::uint8_t* data, std::size_t size)
{
    Impl& d = *impl_;
    if (d.failed)
        return false;
    if (d.closed || size == 0)
        return true;
    if (!data) {
        d.fail("feed() called with no data");
        return false;
    }
    d.in.insert(d.in.end(), data, data + size);
    if (!d.hsDone && d.handshakeRaw.size() < 65536)
        d.handshakeRaw.insert(d.handshakeRaw.end(), data, data + size);
    const bool ok = d.drive();
    if (d.hsDone)
        Bytes().swap(d.handshakeRaw);
    // Drop what mbedtls consumed.
    if (d.inPos > 0) {
        d.in.erase(d.in.begin(), d.in.begin() + static_cast<std::ptrdiff_t>(d.inPos));
        d.inPos = 0;
    }
    return ok;
}

Bytes ServerSession::takeOutgoing()
{
    Bytes o;
    o.swap(impl_->out);
    return o;
}

Bytes ServerSession::takePlaintext()
{
    Bytes p;
    p.swap(impl_->plain);
    return p;
}

bool ServerSession::send(const std::uint8_t* data, std::size_t size)
{
    Impl& d = *impl_;
    if (d.failed)
        return false;
    if (d.closed) {
        return false;  // not an error of the connection: nothing more can be sent on it
    }
    if (size == 0)
        return true;
    if (!data) {
        d.fail("send() called with no data");
        return false;
    }
    if (!d.hsDone) {
        d.pendingSend.insert(d.pendingSend.end(), data, data + size);
        return true;
    }
    return d.writeAll(data, size);
}

void ServerSession::close()
{
    Impl& d = *impl_;
    if (d.hsDone && !d.failed && !d.closed)
        mbedtls_ssl_close_notify(&d.ssl);  // queued in takeOutgoing(); we never wait for the DS's reply
    d.closed = true;
    d.pendingSend.clear();
}

bool ServerSession::handshakeDone() const { return impl_->hsDone; }
bool ServerSession::failed() const { return impl_->failed; }
std::string ServerSession::error() const { return impl_->error; }
std::string ServerSession::cipherName() const { return impl_->cipher; }

}  // namespace Tls
