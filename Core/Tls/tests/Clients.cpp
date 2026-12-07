#include "Clients.hpp"

#include <cstring>

using Tls::Bytes;

namespace cl {

const Tls::ServerCreds& creds()
{
    static const Tls::ServerCreds c = [] {
        std::string error;
        auto r = Tls::makeServerCreds(fx::fakeWii().wii, error);
        return r ? *r : Tls::ServerCreds{};
    }();
    return c;
}

const Tls::ServerContext& context()
{
    static const std::unique_ptr<Tls::ServerContext> ctx = [] {
        std::string error;
        auto c = Tls::ServerContext::create(creds(), error);
        if (!c)
            std::printf("ServerContext::create failed: %s\n", error.c_str());
        return c;
    }();
    return *ctx;
}

namespace {

int bioSend(void* p, const unsigned char* buf, std::size_t len)
{
    auto* c = static_cast<MbedClient*>(p);
    c->out.insert(c->out.end(), buf, buf + len);
    return static_cast<int>(len);
}

int bioRecv(void* p, unsigned char* buf, std::size_t len)
{
    auto* c = static_cast<MbedClient*>(p);
    const std::size_t avail = c->in.size() - c->inPos;
    if (avail == 0)
        return MBEDTLS_ERR_SSL_WANT_READ;
    const std::size_t n = std::min(len, avail);
    std::memcpy(buf, c->in.data() + c->inPos, n);
    c->inPos += n;
    if (c->inPos == c->in.size()) {
        c->in.clear();
        c->inPos = 0;
    }
    return static_cast<int>(n);
}

}  // namespace

MbedClient::MbedClient() : MbedClient(Options{}) {}

MbedClient::MbedClient(const Options& o) : suites(o.suites)
{
    Tls::detail::ensureThreading();
    suites.push_back(0);
    mbedtls_ssl_config_init(&conf);
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    mbedtls_ssl_conf_rng(&conf, Tls::detail::osRandom, nullptr);
    mbedtls_ssl_conf_min_version(&conf, MBEDTLS_SSL_MAJOR_VERSION_3, o.minMinor);
    mbedtls_ssl_conf_max_version(&conf, MBEDTLS_SSL_MAJOR_VERSION_3, o.maxMinor);
    mbedtls_ssl_conf_arc4_support(&conf, MBEDTLS_SSL_ARC4_ENABLED);
    mbedtls_ssl_conf_ciphersuites(&conf, suites.data());
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);  // the chain ends at a Nintendo CA we do not have
    mbedtls_ssl_setup(&ssl, &conf);
    mbedtls_ssl_set_bio(&ssl, this, bioSend, bioRecv, nullptr);
}

MbedClient::~MbedClient()
{
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
}

int MbedClient::handshakeStep()
{
    lastRet = mbedtls_ssl_handshake(&ssl);
    return lastRet;
}

bool MbedClient::write(const Bytes& data)
{
    std::size_t off = 0;
    while (off < data.size()) {
        const int r = mbedtls_ssl_write(&ssl, data.data() + off, data.size() - off);
        if (r <= 0) {
            lastRet = r;
            return false;
        }
        off += static_cast<std::size_t>(r);
    }
    return true;
}

int MbedClient::read(Bytes& plain)
{
    unsigned char buf[4096];
    for (;;) {
        const int r = mbedtls_ssl_read(&ssl, buf, sizeof buf);
        if (r > 0) {
            plain.insert(plain.end(), buf, buf + r);
            continue;
        }
        lastRet = r;
        return r;
    }
}

bool pump(Tls::ServerSession& server, MbedClient& client, std::size_t chunk)
{
    for (int round = 0; round < 10000; ++round) {
        bool moved = false;
        if (!client.out.empty()) {
            Bytes data;
            data.swap(client.out);
            const std::size_t step = chunk ? chunk : data.size();
            for (std::size_t off = 0; off < data.size(); off += step) {
                const std::size_t n = std::min(step, data.size() - off);
                if (!server.feed(data.data() + off, n))
                    return false;
            }
            moved = true;
        }
        Bytes toClient = server.takeOutgoing();
        if (!toClient.empty()) {
            client.in.insert(client.in.end(), toClient.begin(), toClient.end());
            moved = true;
        }
        if (client.ssl.state != MBEDTLS_SSL_HANDSHAKE_OVER) {
            const int r = client.handshakeStep();
            if (r != 0 && r != MBEDTLS_ERR_SSL_WANT_READ) {
                // Deliver the client's alert to the server so it can report it.
                Bytes alert;
                alert.swap(client.out);
                if (!alert.empty())
                    server.feed(alert.data(), alert.size());
                return !server.failed();
            }
        }
        if (!moved && client.out.empty())
            return !server.failed();
    }
    return !server.failed();
}

bool handshake(Tls::ServerSession& server, MbedClient& client, std::string& why, std::size_t chunk)
{
    pump(server, client, chunk);
    if (server.failed()) {
        why = "server: " + server.error();
        return false;
    }
    if (client.ssl.state != MBEDTLS_SSL_HANDSHAKE_OVER) {
        why = "client: " + Tls::detail::mbedtlsText(client.lastRet);
        return false;
    }
    if (!server.handshakeDone()) {
        why = "server handshake not done";
        return false;
    }
    return true;
}

}  // namespace cl
