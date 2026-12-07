// Hostile or broken peers: no crash, a clear error, and nothing waiting forever.
#include "Clients.hpp"

using Tls::Bytes;
using namespace Tls::detail;

namespace {

std::uint32_t g_seed = 0xC0FFEE;
std::uint32_t rnd()
{
    g_seed = g_seed * 1664525u + 1013904223u;
    return g_seed >> 8;
}

Bytes clientHello(std::uint16_t recordVersion, std::uint16_t helloVersion, const std::vector<std::uint16_t>& suites,
                  const Bytes& extensions = {})
{
    Bytes body = {static_cast<std::uint8_t>(helloVersion >> 8), static_cast<std::uint8_t>(helloVersion)};
    body.insert(body.end(), 32, 0x42);
    body.push_back(0);
    body.push_back(static_cast<std::uint8_t>(suites.size() * 2 >> 8));
    body.push_back(static_cast<std::uint8_t>(suites.size() * 2));
    for (auto s : suites) {
        body.push_back(static_cast<std::uint8_t>(s >> 8));
        body.push_back(static_cast<std::uint8_t>(s));
    }
    body.push_back(1);
    body.push_back(0);
    if (!extensions.empty()) {
        body.push_back(static_cast<std::uint8_t>(extensions.size() >> 8));
        body.push_back(static_cast<std::uint8_t>(extensions.size()));
        body.insert(body.end(), extensions.begin(), extensions.end());
    }
    const Bytes msg = cat({Bytes{1, 0, static_cast<std::uint8_t>(body.size() >> 8), static_cast<std::uint8_t>(body.size())}, body});
    return cat({Bytes{22, static_cast<std::uint8_t>(recordVersion >> 8), static_cast<std::uint8_t>(recordVersion),
                      static_cast<std::uint8_t>(msg.size() >> 8), static_cast<std::uint8_t>(msg.size())},
                msg});
}

// The server answered with an SSL 3.0 ServerHello choosing `suite`.
bool isSsl3ServerHello(const Bytes& out, std::uint16_t suite)
{
    // 16 03 00 len | 02 len24 | 03 00 | random32 | sidLen sid | suite
    if (out.size() < 5 + 4 + 2 + 32 + 1 || out[0] != 22 || out[1] != 3 || out[2] != 0 || out[5] != 2)
        return false;
    if (out[9] != 3 || out[10] != 0)
        return false;
    const std::size_t sid = out[43];
    return out.size() > 45 + sid && (out[44 + sid] << 8 | out[45 + sid]) == suite;
}

std::string feedAll(const Bytes& data)
{
    Tls::ServerSession s(cl::context());
    s.feed(data.data(), data.size());
    s.takeOutgoing();
    return s.failed() ? s.error() : std::string();
}

}  // namespace

TEST(garbage_is_refused_clearly)
{
    for (int i = 0; i < 200; ++i) {
        Bytes junk(1 + rnd() % 300);
        for (auto& b : junk)
            b = static_cast<std::uint8_t>(rnd());
        junk[0] = static_cast<std::uint8_t>(junk[0] | 0x01);  // avoid an accidental valid SSLv2 hello header
        Tls::ServerSession s(cl::context());
        const bool ok = s.feed(junk.data(), junk.size());
        CHECK(ok == !s.failed());
        if (s.failed())
            CHECK(!s.error().empty());
        s.takeOutgoing();
    }
}

TEST(plain_http_on_the_ssl_port)
{
    const std::string e = feedAll(th::bytes("GET /ac HTTP/1.0\r\nHost: nas.nintendowifi.net\r\n\r\n"));
    CHECK_MSG(e.find("plain HTTP") != std::string::npos, e);
}

TEST(oversized_and_bad_records)
{
    std::string e = feedAll(cat({fromHex("160300ffff"), Bytes(100, 0)}));
    CHECK_MSG(!e.empty(), "oversized record accepted");
    e = feedAll(cat({fromHex("1703000005"), Bytes(5, 1)}));  // application data before any handshake
    CHECK_MSG(!e.empty(), "application data before handshake accepted");
    e = feedAll(cat({fromHex("1503000002"), Bytes{2, 40}}));  // the client's own fatal alert
    CHECK_MSG(e.find("handshake_failure") != std::string::npos, e);
    e = feedAll(fromHex("1603000000"));  // empty handshake record
    CHECK_MSG(!e.empty(), "empty handshake record accepted");
    e = feedAll(fromHex("16030000040100ffff"));  // ClientHello claiming 64 KB
    CHECK_MSG(!e.empty(), "absurd ClientHello length accepted");
}

TEST(truncated_hello_waits_without_failing)
{
    const Bytes hello = clientHello(0x0300, 0x0300, {0x0004, 0x0005});
    for (std::size_t n = 1; n < hello.size(); ++n) {
        Tls::ServerSession s(cl::context());
        CHECK(s.feed(hello.data(), n));
        CHECK(!s.failed());
        CHECK(s.takeOutgoing().empty());
        CHECK(s.feed(hello.data() + n, hello.size() - n));
        CHECK_MSG(isSsl3ServerHello(s.takeOutgoing(), 0x0004), "split at " + std::to_string(n));
    }
}

TEST(client_offering_no_rc4)
{
    const std::string e = feedAll(clientHello(0x0300, 0x0300, {0x002F, 0x0035, 0x000A}));
    CHECK_MSG(e.find("no RC4") != std::string::npos, e);
}

TEST(tls_client_hellos_get_ssl3_server_hello)
{
    // SNI + renegotiation_info + signature_algorithms, as a modern client sends them.
    const Bytes sni = fromHex("0000000e000c0000096c6f63616c686f7374");
    const Bytes reneg = fromHex("ff01000100");
    const Bytes sigalgs = fromHex("000d0004000204010201");
    for (std::uint16_t v : {std::uint16_t{0x0301}, std::uint16_t{0x0302}, std::uint16_t{0x0303}}) {
        Tls::ServerSession s(cl::context());
        const Bytes hello = clientHello(0x0301, v, {0xC02F, 0x002F, 0x0005, 0x0004}, cat({sni, reneg, sigalgs}));
        CHECK(s.feed(hello.data(), hello.size()));
        CHECK_MSG(isSsl3ServerHello(s.takeOutgoing(), 0x0005), "version " + std::to_string(v));
    }
}

TEST(sslv2_format_client_hello)
{
    // SSLv2-compatible ClientHello (old clients): version 3.0, cipher specs RC4-SHA/RC4-MD5, 16-byte challenge.
    Bytes body = {0x01, 0x03, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x10,
                  0x00, 0x00, 0x05, 0x00, 0x00, 0x04};
    body.insert(body.end(), 16, 0x33);
    const Bytes msg = cat({Bytes{static_cast<std::uint8_t>(0x80 | (body.size() >> 8)), static_cast<std::uint8_t>(body.size())}, body});
    Tls::ServerSession s(cl::context());
    CHECK_MSG(s.feed(msg.data(), msg.size()), s.error());
    CHECK(isSsl3ServerHello(s.takeOutgoing(), 0x0005));
}

TEST(tampered_finished_and_data)
{
    {
        Tls::ServerSession server(cl::context());
        ds::DsClient c({0x0005});
        const Bytes hello = c.clientHello();
        server.feed(hello.data(), hello.size());
        CHECK(c.readServerHello(server.takeOutgoing()));
        Bytes flight = c.clientFlight();
        flight[flight.size() - 3] ^= 0x01;  // inside the encrypted Finished / MAC
        CHECK(!server.feed(flight.data(), flight.size()));
        CHECK_MSG(server.error().find("integrity") != std::string::npos
                      || server.error().find("Finished") != std::string::npos,
                  server.error());
    }
    {
        Tls::ServerSession server(cl::context());
        ds::DsClient c({0x0004});
        const Bytes hello = c.clientHello();
        server.feed(hello.data(), hello.size());
        CHECK(c.readServerHello(server.takeOutgoing()));
        const Bytes flight = c.clientFlight();
        CHECK(server.feed(flight.data(), flight.size()));
        CHECK(c.readServerFinished(server.takeOutgoing()));
        Bytes data = c.encrypt(th::bytes("GET / HTTP/1.0\r\n\r\n"));
        data[7] ^= 0x80;
        CHECK(!server.feed(data.data(), data.size()));
        CHECK_MSG(server.error().find("integrity") != std::string::npos, server.error());
        // After a failure everything is refused, quietly.
        CHECK(!server.feed(data.data(), data.size()));
        CHECK(!server.send(data.data(), data.size()));
    }
}

TEST(api_misuse)
{
    Tls::ServerSession s(cl::context());
    CHECK(s.feed(nullptr, 0));
    CHECK(s.send(nullptr, 0));
    CHECK(s.cipherName().empty());
    CHECK(!s.handshakeDone());
    CHECK(!s.feed(nullptr, 5));
    CHECK(s.failed());
    s.close();
    s.close();
}

TEST(fuzz_client_messages)
{
    // Mutated DS handshakes: random flips, truncations and insertions at every stage. Must never crash.
    int failures = 0, completions = 0;
    for (int i = 0; i < 1500; ++i) {
        Tls::ServerSession server(cl::context());
        ds::DsClient c(rnd() & 1 ? std::vector<std::uint16_t>{0x0004, 0x0005} : std::vector<std::uint16_t>{0x0005});
        Bytes hello = c.clientHello();
        const int stage = static_cast<int>(rnd() % 3);
        auto mutate = [&](Bytes& b) {
            const int kind = static_cast<int>(rnd() % 4);
            if (b.empty())
                return;
            if (kind == 0) {
                for (int k = 0; k < 1 + static_cast<int>(rnd() % 4); ++k)
                    b[rnd() % b.size()] = static_cast<std::uint8_t>(rnd());
            } else if (kind == 1) {
                b.resize(rnd() % b.size());
            } else if (kind == 2) {
                b.insert(b.begin() + static_cast<std::ptrdiff_t>(rnd() % b.size()), static_cast<std::uint8_t>(rnd()));
            } else {
                b[3 + rnd() % 2] = static_cast<std::uint8_t>(rnd());  // record length bytes
            }
        };
        auto feedChunks = [&](const Bytes& b) {
            std::size_t off = 0;
            while (off < b.size()) {
                const std::size_t n = std::min<std::size_t>(1 + rnd() % 64, b.size() - off);
                if (!server.feed(b.data() + off, n))
                    return false;
                off += n;
            }
            return true;
        };
        if (stage == 0)
            mutate(hello);
        if (!feedChunks(hello) || !c.readServerHello(server.takeOutgoing())) {
            failures += server.failed();
            if (server.failed())
                CHECK(!server.error().empty());
            continue;
        }
        Bytes flight = c.clientFlight();
        if (stage == 1)
            mutate(flight);
        if (!feedChunks(flight) || !c.readServerFinished(server.takeOutgoing())) {
            failures += server.failed();
            if (server.failed())
                CHECK(!server.error().empty());
            continue;
        }
        Bytes data = c.encrypt(th::bytes("GET /download HTTP/1.0\r\n\r\n"));
        if (stage == 2)
            mutate(data);
        if (!feedChunks(data)) {
            ++failures;
            CHECK(!server.error().empty());
            continue;
        }
        ++completions;
    }
    std::printf("    %d mutated sessions failed cleanly, %d completed\n", failures, completions);
    CHECK(failures > 500);
}
