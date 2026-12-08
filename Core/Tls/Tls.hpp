// Core/Tls: the SSL 3.0 server a Nintendo DS talks to, plus the certificate work it needs.
// Plain C++20, no Qt, no exceptions across the API. Sans-IO: the caller owns the sockets.
// Contract: docs/DESIGN.md ("Core/Tls API"). Details and DS quirks: Core/Tls/README.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Tls {

using Bytes = std::vector<std::uint8_t>;

// The user's Wii certificate, imported once.
struct WiiCert {
    std::string certPem;   // NWC certificate
    std::string keyPem;    // NWC private key
    std::string subject;   // for display
    std::string notAfter;  // ISO date, for display
};
// Reads a PKCS#12 file (the Wii's uses legacy PBE: RC2-40 / 3DES with SHA-1). Password default "alpine".
std::optional<WiiCert> importPkcs12(const Bytes& p12, const std::string& password, std::string& error);
// Also accept the already-extracted pair (NWC.crt + NWC.key in PEM).
std::optional<WiiCert> importPem(const std::string& certPem, const std::string& keyPem, std::string& error);

// What the DS is shown: a fresh 1024-bit RSA key, CN=*.*.*, SHA-1, signed by the Wii cert, chain = server + NWC.
struct ServerCreds { std::string chainPem; std::string keyPem; };
std::optional<ServerCreds> makeServerCreds(const WiiCert& wii, std::string& error);

class ServerContext {                     // one per app; immutable after creation; thread-safe to share
public:
    static std::unique_ptr<ServerContext> create(const ServerCreds& creds, std::string& error);
    ~ServerContext();
    ServerContext(const ServerContext&) = delete;
    ServerContext& operator=(const ServerContext&) = delete;

private:
    friend class ServerSession;
    struct Impl;
    ServerContext();
    std::unique_ptr<Impl> impl_;
};

class ServerSession {                     // one per TCP connection; not thread-safe; never blocks
public:
    explicit ServerSession(const ServerContext& ctx);
    ~ServerSession();
    ServerSession(const ServerSession&) = delete;
    ServerSession& operator=(const ServerSession&) = delete;

    bool feed(const std::uint8_t* data, std::size_t size);   // bytes read from the socket; false = fatal
    Bytes takeOutgoing();                                     // bytes to write to the socket now
    Bytes takePlaintext();                                    // decrypted application data received so far
    bool send(const std::uint8_t* data, std::size_t size);    // encrypt application data (then takeOutgoing)
    void close();                                             // queue nothing that waits for the DS: it never sends close_notify
    bool handshakeDone() const;
    bool failed() const;
    std::string error() const;                                // human sentence, e.g. "client offered no RC4 cipher"
    std::string cipherName() const;                           // "SSLv3 RC4-SHA"

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
