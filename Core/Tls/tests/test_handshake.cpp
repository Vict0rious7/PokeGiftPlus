// Full handshakes in-process: an Mbed TLS client, and a hand-written client shaped like the DS's.
#include "Clients.hpp"

#include <atomic>
#include <thread>

using Tls::Bytes;
using namespace Tls::detail;

namespace {

Bytes pattern(std::size_t n, std::uint8_t seed)
{
    Bytes b(n);
    for (std::size_t i = 0; i < n; ++i)
        b[i] = static_cast<std::uint8_t>(seed + i * 31 + (i >> 8));
    return b;
}

// Exchanges data both ways after the handshake; returns an empty string when everything round-tripped.
std::string roundTrip(Tls::ServerSession& server, cl::MbedClient& client, const Bytes& up, const Bytes& down,
                      std::size_t chunk = 0)
{
    if (!client.write(up))
        return "client write failed: " + mbedtlsText(client.lastRet);
    if (!cl::pump(server, client, chunk))
        return "server: " + server.error();
    Bytes got = server.takePlaintext();
    if (got != up)
        return "server received " + std::to_string(got.size()) + " bytes, expected " + std::to_string(up.size());
    if (!server.send(down.data(), down.size()))
        return "server send failed: " + server.error();
    const Bytes wire = server.takeOutgoing();
    client.in.insert(client.in.end(), wire.begin(), wire.end());
    Bytes back;
    client.read(back);
    if (back != down)
        return "client received " + std::to_string(back.size()) + " bytes, expected " + std::to_string(down.size());
    return {};
}

struct DsRun {
    explicit DsRun(std::vector<std::uint16_t> suites) : client(std::move(suites)) {}
    std::string error;
    ds::DsClient client;
    Bytes reply;
};

// Drives a DS-shaped client through a handshake and one HTTP-ish exchange. chunk = server feed granularity.
void runDs(DsRun& run, std::size_t chunk, Tls::ServerSession& server)
{
    auto feed = [&](const Bytes& b) {
        const std::size_t step = chunk ? chunk : b.size();
        for (std::size_t off = 0; off < b.size(); off += step)
            if (!server.feed(b.data() + off, std::min(step, b.size() - off)))
                return false;
        return true;
    };
    if (!feed(run.client.clientHello())) {
        run.error = "server rejected ClientHello: " + server.error();
        return;
    }
    if (!run.client.readServerHello(server.takeOutgoing())) {
        run.error = "client: " + run.client.error;
        return;
    }
    if (!feed(run.client.clientFlight())) {
        run.error = "server rejected the client flight: " + server.error();
        return;
    }
    if (!server.handshakeDone()) {
        run.error = "server handshake not done";
        return;
    }
    if (!run.client.readServerFinished(server.takeOutgoing())) {
        run.error = "client: " + run.client.error;
        return;
    }
    const Bytes request = th::bytes("GET /download?action=count HTTP/1.0\r\nHost: dls1.nintendowifi.net\r\n\r\n");
    if (!feed(run.client.encrypt(request)) || server.takePlaintext() != request) {
        run.error = "server did not get the request: " + server.error();
        return;
    }
    const Bytes response = th::bytes("HTTP/1.0 200 OK\r\nContent-Length: 1\r\n\r\n1");
    server.send(response.data(), response.size());
    server.close();
    if (!run.client.read(server.takeOutgoing(), run.reply) || run.reply != response) {
        run.error = "client did not get the response: " + run.client.error;
        return;
    }
}

}  // namespace

TEST(handshake_rc4_sha_and_md5)
{
    for (int suite : {MBEDTLS_TLS_RSA_WITH_RC4_128_SHA, MBEDTLS_TLS_RSA_WITH_RC4_128_MD5}) {
        cl::MbedClient::Options o;
        o.suites = {suite};
        cl::MbedClient client(o);
        Tls::ServerSession server(cl::context());
        std::string why;
        CHECK_MSG(cl::handshake(server, client, why), why);
        CHECK_MSG(server.cipherName() == (suite == MBEDTLS_TLS_RSA_WITH_RC4_128_SHA ? "SSLv3 RC4-SHA" : "SSLv3 RC4-MD5"),
                  server.cipherName());
        CHECK(std::string(mbedtls_ssl_get_version(&client.ssl)) == "SSLv3.0");
        const std::string r = roundTrip(server, client, th::bytes("GET / HTTP/1.0\r\n\r\n"), th::bytes("HTTP/1.0 200 OK\r\n\r\nhi"));
        CHECK_MSG(r.empty(), r);
        CHECK(!server.failed());
        CHECK(server.error().empty());
    }
}

TEST(handshake_follows_client_preference)
{
    // Like v1 (stunnel left OpenSSL at client preference), the client's first RC4 suite wins.
    cl::MbedClient::Options o;
    o.suites = {MBEDTLS_TLS_RSA_WITH_RC4_128_MD5, MBEDTLS_TLS_RSA_WITH_RC4_128_SHA};
    cl::MbedClient client(o);
    Tls::ServerSession server(cl::context());
    std::string why;
    CHECK_MSG(cl::handshake(server, client, why), why);
    CHECK(server.cipherName() == "SSLv3 RC4-MD5");
}

TEST(handshake_large_data_both_ways)
{
    cl::MbedClient client;
    Tls::ServerSession server(cl::context());
    std::string why;
    CHECK_MSG(cl::handshake(server, client, why), why);
    // 200 KB each way: many 16 KB records.
    const std::string r = roundTrip(server, client, pattern(200000, 1), pattern(200001, 7));
    CHECK_MSG(r.empty(), r);
}

TEST(handshake_fed_one_byte_at_a_time)
{
    cl::MbedClient client;
    Tls::ServerSession server(cl::context());
    std::string why;
    CHECK_MSG(cl::handshake(server, client, why, 1), why);
    const std::string r = roundTrip(server, client, pattern(5000, 3), pattern(3000, 9), 1);
    CHECK_MSG(r.empty(), r);
    const std::string r2 = roundTrip(server, client, pattern(40000, 5), pattern(10, 2), 1777);
    CHECK_MSG(r2.empty(), r2);
}

TEST(send_before_handshake_is_queued)
{
    cl::MbedClient client;
    Tls::ServerSession server(cl::context());
    const Bytes early = th::bytes("queued before the handshake");
    CHECK(server.send(early.data(), early.size()));
    std::string why;
    CHECK_MSG(cl::handshake(server, client, why), why);
    Bytes got;
    client.read(got);
    CHECK(got == early);
}

TEST(close_sends_close_notify_and_ignores_the_rest)
{
    cl::MbedClient client;
    Tls::ServerSession server(cl::context());
    std::string why;
    CHECK_MSG(cl::handshake(server, client, why), why);
    const Bytes resp = th::bytes("bye");
    CHECK(server.send(resp.data(), resp.size()));
    server.close();
    const Bytes wire = server.takeOutgoing();
    client.in.insert(client.in.end(), wire.begin(), wire.end());
    Bytes got;
    CHECK(client.read(got) == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY);
    CHECK(got == resp);
    // The DS never answers with its close_notify; whatever it sends after is ignored, not an error.
    CHECK(server.feed(reinterpret_cast<const std::uint8_t*>("junk"), 4));
    CHECK(!server.failed());
    CHECK(!server.send(resp.data(), resp.size()));
    CHECK(!server.failed());
}

TEST(client_vanishing_without_close_notify_is_clean)
{
    cl::MbedClient client;
    Tls::ServerSession server(cl::context());
    std::string why;
    CHECK_MSG(cl::handshake(server, client, why), why);
    const std::string r = roundTrip(server, client, th::bytes("req"), th::bytes("resp"));
    CHECK_MSG(r.empty(), r);
    // The socket just closes: nothing to feed, nothing pending, no error.
    CHECK(!server.failed());
    CHECK(server.error().empty());
    CHECK(server.takeOutgoing().empty());
}

TEST(client_sending_close_notify_is_clean)
{
    cl::MbedClient client;
    Tls::ServerSession server(cl::context());
    std::string why;
    CHECK_MSG(cl::handshake(server, client, why), why);
    mbedtls_ssl_close_notify(&client.ssl);
    CHECK(server.feed(client.out.data(), client.out.size()));
    CHECK(!server.failed());
}

TEST(tls12_client_negotiates_down_to_ssl3)
{
    cl::MbedClient::Options o;
    o.maxMinor = MBEDTLS_SSL_MINOR_VERSION_3;  // offers TLS 1.2, accepts down to SSL 3.0
    cl::MbedClient client(o);
    Tls::ServerSession server(cl::context());
    std::string why;
    CHECK_MSG(cl::handshake(server, client, why), why);
    CHECK(std::string(mbedtls_ssl_get_version(&client.ssl)) == "SSLv3.0");
    CHECK(server.cipherName() == "SSLv3 RC4-SHA");
}

TEST(tls_only_client_fails_with_clear_error)
{
    cl::MbedClient::Options o;
    o.minMinor = MBEDTLS_SSL_MINOR_VERSION_1;
    o.maxMinor = MBEDTLS_SSL_MINOR_VERSION_3;
    cl::MbedClient client(o);
    Tls::ServerSession server(cl::context());
    std::string why;
    CHECK(!cl::handshake(server, client, why));
    CHECK(server.failed());
    CHECK_MSG(server.error().find("refuses SSL 3.0") != std::string::npos, server.error());
}

TEST(ds_shaped_client_rc4_md5_and_sha)
{
    for (auto suites : {std::vector<std::uint16_t>{0x0004, 0x0005}, std::vector<std::uint16_t>{0x0005, 0x0004},
                        std::vector<std::uint16_t>{0x0004}, std::vector<std::uint16_t>{0x0005}}) {
        Tls::ServerSession server(cl::context());
        DsRun run(suites);
        runDs(run, 0, server);
        CHECK_MSG(run.error.empty(), run.error);
        CHECK(run.client.suite == suites.front());
        CHECK(server.cipherName() == (suites.front() == 4 ? "SSLv3 RC4-MD5" : "SSLv3 RC4-SHA"));
        CHECK(run.client.sawCloseNotify);
        CHECK(!server.failed());
    }
}

TEST(ds_shaped_client_sees_server_then_wii_certificate)
{
    Tls::ServerSession server(cl::context());
    DsRun run({0x0004, 0x0005});
    runDs(run, 0, server);
    CHECK_MSG(run.error.empty(), run.error);
    CHECK(run.client.chain.size() == 2);
    // The chain on the wire is exactly the creds' chain: server certificate, then the Wii certificate.
    const std::string& pem = cl::creds().chainPem;
    const std::string first = pem.substr(0, pem.find("-----END CERTIFICATE-----") + 26);
    CHECK(derToPem(run.client.chain[0], "CERTIFICATE") == first);
    CHECK(run.client.chain[1] == fx::fakeWii().certDer);
}

TEST(ds_shaped_client_fragmented_feeds)
{
    for (std::size_t chunk : {std::size_t{1}, std::size_t{2}, std::size_t{5}, std::size_t{7}, std::size_t{133}}) {
        Tls::ServerSession server(cl::context());
        DsRun run({0x0004, 0x0005});
        runDs(run, chunk, server);
        CHECK_MSG(run.error.empty(), "chunk " + std::to_string(chunk) + ": " + run.error);
    }
}

TEST(sessions_on_many_threads_share_one_context)
{
    std::atomic<int> ok{0}, bad{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 6; ++t) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < 8; ++i) {
                Tls::ServerSession server(cl::context());
                DsRun run({static_cast<std::uint16_t>(4 + (i & 1))});
                runDs(run, static_cast<std::size_t>(t + 1), server);
                (run.error.empty() ? ok : bad)++;
            }
        });
    }
    for (auto& th : threads)
        th.join();
    CHECK_MSG(bad == 0, std::to_string(bad.load()) + " sessions failed");
    CHECK(ok == 48);
}
