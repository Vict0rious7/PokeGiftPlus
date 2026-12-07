// Internal helpers of Core/Tls. Not part of the contract; the tests and tools use them.
#pragma once

#include "Tls.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

typedef struct mbedtls_pk_context mbedtls_pk_context;

namespace Tls::detail {

// ---- Randomness and threading -------------------------------------------------------------------

// mbedtls f_rng backed by the OS CSPRNG (arc4random_buf, getrandom, BCryptGenRandom). Thread-safe.
int osRandom(void* unused, unsigned char* out, std::size_t len);
// Installs std::mutex based mbedtls mutexes once per process. Called by every entry point.
void ensureThreading();

// "-0x7380 SSL - The server has no ciphersuites in common with the client" style text.
std::string mbedtlsText(int ret);

// ---- Encoding -------------------------------------------------------------------------------------

std::string derToPem(const Bytes& der, std::string_view label);
std::string toHex(const std::uint8_t* data, std::size_t size);
inline std::string toHex(const Bytes& b) { return toHex(b.data(), b.size()); }
Bytes fromHex(std::string_view hex);

// Minimal DER reader over a byte range. Every getter returns false on malformed input and never reads
// past the end. Constructed (definite-length) OCTET STRINGs are flattened; indefinite lengths are refused.
class Der {
public:
    Der() = default;
    Der(const std::uint8_t* p, std::size_t n) : p_(p), end_(p + n) {}
    explicit Der(const Bytes& b) : Der(b.data(), b.size()) {}

    bool atEnd() const { return p_ >= end_; }
    int peekTag() const { return atEnd() ? -1 : *p_; }
    // Reads one element with the given tag; inner = its contents; raw = the whole element (tag+len+contents).
    bool element(int tag, Der* inner, Bytes* raw = nullptr);
    bool sequence(Der& inner) { return element(0x30, &inner); }
    bool set(Der& inner) { return element(0x31, &inner); }
    bool explicitTag(int n, Der& inner) { return element(0xA0 | n, &inner); }
    bool oid(Bytes& out);
    bool integer(long& out);              // small non-negative integers only
    bool integerBytes(Bytes& out);        // raw big-endian contents
    bool octetString(Bytes& out);         // primitive or constructed
    bool implicitOctetString(int n, Bytes& out);  // [n] IMPLICIT OCTET STRING, primitive or constructed
    bool skip();                          // any one element
    const std::uint8_t* pos() const { return p_; }
    std::size_t remaining() const { return static_cast<std::size_t>(end_ - p_); }

private:
    bool header(int& tag, std::size_t& len);
    bool constructedOctets(Der inner, Bytes& out, int depth);
    const std::uint8_t* p_ = nullptr;
    const std::uint8_t* end_ = nullptr;
};

// Minimal DER writer: tlv() wraps contents in a tag and a definite length.
Bytes tlv(int tag, const Bytes& contents);
Bytes cat(std::initializer_list<Bytes> parts);
Bytes derOid(std::initializer_list<std::uint8_t> encoded);
Bytes derInteger(const Bytes& bigEndianUnsigned);
Bytes derInteger(long v);

// ---- RC2 (RFC 2268) ------------------------------------------------------------------------------

class Rc2 {
public:
    Rc2(const std::uint8_t* key, std::size_t keyLen, int effectiveBits);
    void encryptBlock(const std::uint8_t in[8], std::uint8_t out[8]) const;
    void decryptBlock(const std::uint8_t in[8], std::uint8_t out[8]) const;

private:
    std::array<std::uint16_t, 64> k_{};
};

// ---- PKCS#12 / PKCS#5 password based encryption -----------------------------------------------------

// RFC 7292 appendix B.2 key derivation. id: 1 = key, 2 = IV, 3 = MAC key. mdType: an mbedtls_md_type_t.
Bytes pkcs12Kdf(int mdType, const Bytes& bmpPassword, const Bytes& salt, int id, long iterations, std::size_t outLen);
// UTF-8 password to the BMPString PKCS#12 uses (UTF-16BE plus two zero bytes). Empty password -> empty.
Bytes bmpPassword(const std::string& utf8);

// Decrypts data protected by an AlgorithmIdentifier (PKCS#12 PBE or PBES2). algId = the whole DER element.
std::optional<Bytes> pbeDecrypt(const Bytes& algId, const std::string& password, const Bytes& cipherText,
                                std::string& error);
// Encrypts with a PKCS#12 PBE scheme (tests build p12 files with it). oidLast = last arc under
// 1.2.840.113549.1.12.1 (3 = 3-key 3DES, 6 = 40-bit RC2, 5 = 128-bit RC2). Returns the AlgorithmIdentifier too.
Bytes pkcs12PbeEncrypt(int oidLast, const std::string& password, const Bytes& salt, long iterations,
                       const Bytes& plain, Bytes& algIdOut);
// PKCS#12 MAC (HMAC with a KDF-derived key, id 3).
Bytes pkcs12Mac(int mdType, const std::string& password, const Bytes& salt, long iterations, const Bytes& data);

// ---- Certificates ---------------------------------------------------------------------------------

struct CertSpec {
    Bytes serial;                 // big-endian, positive
    Bytes issuerDer;              // full Name element (SEQUENCE), copied byte for byte
    Bytes subjectDer;             // full Name element
    std::int64_t notBefore = 0;   // Unix time, UTC
    std::int64_t notAfter = 0;
    Bytes subjectKeyId;           // empty = no SKI extension
    Bytes authorityKeyId;         // empty = no AKI extension
    bool caBasicConstraints = false;  // add basicConstraints CA:TRUE (test CAs only)
};
// Builds and signs (sha1WithRSAEncryption) an X.509 v3 certificate. Returns DER.
std::optional<Bytes> buildCertificate(const CertSpec& spec, mbedtls_pk_context& subjectKey,
                                      mbedtls_pk_context& issuerKey, std::string& error);
// SHA-1 of the subjectPublicKey BIT STRING contents (RFC 5280 4.2.1.2 method 1, what OpenSSL uses).
Bytes keyIdentifier(mbedtls_pk_context& key);
// Name with one CN attribute as UTF8String, as `openssl req -subj "/CN=..."` writes it.
Bytes nameWithCn(const std::string& cn);
// UTCTime before 2050, GeneralizedTime after (RFC 5280 4.1.2.5).
Bytes derTime(std::int64_t unixTime);
// Generates an RSA key (e = 65537).
bool generateRsa(mbedtls_pk_context& key, unsigned bits, std::string& error);
std::string keyToPem(mbedtls_pk_context& key);

}  // namespace Tls::detail
