// A hand-written SSL 3.0 client shaped like the DS's (seen in WiiLink's wfc-server, nas/tls.go):
// ClientHello 16 03 00 00 2F, SSL 3.0, no session id, two RC4 suites, null compression, no extensions; then
// ClientKeyExchange + ChangeCipherSpec + Finished in one write; never sends close_notify.
// Independent from Mbed TLS's SSL code: only MD5, SHA-1, RC4 and RSA primitives are borrowed.
#pragma once

#include "Harness.hpp"

#include <mbedtls/arc4.h>

#include <memory>

namespace ds {

class DsClient {
public:
    // suites in preference order: 0x0004 = RC4-MD5, 0x0005 = RC4-SHA
    explicit DsClient(std::vector<std::uint16_t> suites = {0x0004, 0x0005});
    ~DsClient();

    Tls::Bytes clientHello();
    // Server's first flight (may arrive in pieces). True once ServerHelloDone has been read.
    bool readServerHello(const Tls::Bytes& data);
    // CKE + CCS + Finished, one buffer.
    Tls::Bytes clientFlight();
    // Server's CCS + Finished (and possibly more). True once the server Finished verified.
    bool readServerFinished(const Tls::Bytes& data);

    Tls::Bytes encrypt(const Tls::Bytes& appData);
    // Decrypts application data records; sets sawCloseNotify on an alert 0.
    bool read(const Tls::Bytes& data, Tls::Bytes& plain);

    std::string error;
    std::uint16_t suite = 0;
    std::vector<Tls::Bytes> chain;  // certificates as sent, DER
    bool sawCloseNotify = false;
    std::uint16_t serverVersion = 0;

private:
    struct Record {
        std::uint8_t type;
        Tls::Bytes body;
    };
    bool nextRecord(Record& r);  // from pending_, decrypting once the server's CCS has been seen
    Tls::Bytes mac(bool client, std::uint64_t seq, std::uint8_t type, const Tls::Bytes& content) const;
    Tls::Bytes finished(bool client) const;
    Tls::Bytes record(std::uint8_t type, const Tls::Bytes& body);
    Tls::Bytes seal(std::uint8_t type, const Tls::Bytes& content);  // MAC + RC4 with the client keys
    bool takeHandshake(Tls::Bytes& msg);

    std::vector<std::uint16_t> suites_;
    Tls::Bytes clientRandom_, serverRandom_, master_, transcript_;
    Tls::Bytes clientMac_, serverMac_;
    std::unique_ptr<mbedtls_arc4_context> clientRc4_, serverRc4_;
    std::uint64_t clientSeq_ = 0, serverSeq_ = 0;
    bool serverEncrypting_ = false;
    bool helloDone_ = false;
    Tls::Bytes pending_, hsBuf_;
    Tls::Bytes serverCertDer_;
};

}  // namespace ds
