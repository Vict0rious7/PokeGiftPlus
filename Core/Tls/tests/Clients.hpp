// In-process clients for handshake tests: an Mbed TLS SSL client wired to a ServerSession through memory.
#pragma once

#include "DsClient.hpp"
#include "Fixtures.hpp"

#include <mbedtls/ssl.h>

namespace cl {

// One ServerContext made from creds signed by the fake Wii certificate, shared by all tests.
const Tls::ServerContext& context();
const Tls::ServerCreds& creds();

struct MbedClient {
    struct Options {
        int minMinor = MBEDTLS_SSL_MINOR_VERSION_0;
        int maxMinor = MBEDTLS_SSL_MINOR_VERSION_0;
        std::vector<int> suites = {MBEDTLS_TLS_RSA_WITH_RC4_128_SHA, MBEDTLS_TLS_RSA_WITH_RC4_128_MD5};
    };
    MbedClient();
    explicit MbedClient(const Options& o);
    ~MbedClient();
    MbedClient(const MbedClient&) = delete;
    MbedClient& operator=(const MbedClient&) = delete;

    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    std::vector<int> suites;
    Tls::Bytes in, out;  // in: from server; out: to server
    std::size_t inPos = 0;
    int lastRet = 0;

    int handshakeStep();  // 0 done, WANT_READ, or an error
    bool write(const Tls::Bytes& data);
    int read(Tls::Bytes& plain);  // appends; returns the last mbedtls_ssl_read code
};

// Moves bytes both ways until neither side has anything left to say, feeding the server in chunks of
// `chunk` bytes (0 = all at once). Returns false if the server failed.
bool pump(Tls::ServerSession& server, MbedClient& client, std::size_t chunk = 0);

// Full handshake with an Mbed TLS client; returns false and fills `why` on failure.
bool handshake(Tls::ServerSession& server, MbedClient& client, std::string& why, std::size_t chunk = 0);

}  // namespace cl
