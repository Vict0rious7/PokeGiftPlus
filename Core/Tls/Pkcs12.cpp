// PKCS#12 import (RFC 7292) and the PEM pair route.
// Mbed TLS has the primitives but no PFX parser and no RC2, so the container walk, the PKCS#12 KDF and the
// PBE schemes are here. Supported: pbeWithSHA1And{40,128}BitRC2-CBC, {2,3}-KeyTripleDES-CBC, {40,128}BitRC4,
// and PBES2 (PBKDF2 + AES-CBC / DES-EDE3-CBC) as written by OpenSSL 3 by default. MAC: HMAC-SHA1/224/256/384/512.
#include "TlsInternal.hpp"

#include <mbedtls/aes.h>
#include <mbedtls/arc4.h>
#include <mbedtls/des.h>
#include <mbedtls/md.h>
#include <mbedtls/pem.h>
#include <mbedtls/pk.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/x509_crt.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Tls::detail {

namespace {

constexpr long kMaxIterations = 10'000'000;  // refuse absurd counts instead of hanging

const Bytes kOidPkcs12PbePrefix = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x0C, 0x01};
const Bytes kOidPbes2 = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x05, 0x0D};
const Bytes kOidPbkdf2 = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x05, 0x0C};
const Bytes kOidHmacPrefix = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x02};  // + 7 sha1, 8 sha224, 9 sha256, 10, 11
const Bytes kOidAesCbcPrefix = {0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x01};  // + 2, 22, 42
const Bytes kOidDesEde3Cbc = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x03, 0x07};
const Bytes kOidData = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x07, 0x01};
const Bytes kOidSignedData = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x07, 0x02};
const Bytes kOidEncryptedData = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x07, 0x06};
const Bytes kOidBagPrefix = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x0C, 0x0A, 0x01};  // + 1 key, 2 shrouded, 3 cert, 6 nested
const Bytes kOidX509Certificate = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x09, 0x16, 0x01};
const Bytes kOidLocalKeyId = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x09, 0x15};
const Bytes kOidSha1 = {0x2B, 0x0E, 0x03, 0x02, 0x1A};
const Bytes kOidSha2Prefix = {0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02};  // + 1 sha256, 2 sha384, 3 sha512, 4 sha224

bool hasPrefix(const Bytes& oid, const Bytes& prefix, int& last)
{
    if (oid.size() != prefix.size() + 1 || !std::equal(prefix.begin(), prefix.end(), oid.begin()))
        return false;
    last = oid.back();
    return true;
}

mbedtls_md_type_t digestFromOid(const Bytes& oid)
{
    int last = 0;
    if (oid == kOidSha1)
        return MBEDTLS_MD_SHA1;
    if (hasPrefix(oid, kOidSha2Prefix, last)) {
        switch (last) {
        case 1: return MBEDTLS_MD_SHA256;
        case 2: return MBEDTLS_MD_SHA384;
        case 3: return MBEDTLS_MD_SHA512;
        case 4: return MBEDTLS_MD_SHA224;
        default: break;
        }
    }
    return MBEDTLS_MD_NONE;
}

mbedtls_md_type_t hmacFromOid(const Bytes& oid)
{
    int last = 0;
    if (!hasPrefix(oid, kOidHmacPrefix, last))
        return MBEDTLS_MD_NONE;
    switch (last) {
    case 7: return MBEDTLS_MD_SHA1;
    case 8: return MBEDTLS_MD_SHA224;
    case 9: return MBEDTLS_MD_SHA256;
    case 10: return MBEDTLS_MD_SHA384;
    case 11: return MBEDTLS_MD_SHA512;
    default: return MBEDTLS_MD_NONE;
    }
}

// Removes PKCS#7 padding. False = bad padding, the usual sign of a wrong password.
bool unpad(Bytes& data, std::size_t block)
{
    if (data.empty() || data.size() % block != 0)
        return false;
    const std::uint8_t n = data.back();
    if (n == 0 || n > block)
        return false;
    for (std::size_t i = data.size() - n; i < data.size(); ++i)
        if (data[i] != n)
            return false;
    data.resize(data.size() - n);
    return true;
}

Bytes pad(const Bytes& data, std::size_t block)
{
    Bytes out = data;
    const std::size_t n = block - data.size() % block;
    out.insert(out.end(), n, static_cast<std::uint8_t>(n));
    return out;
}

bool rc2Cbc(bool encrypt, const Bytes& key, int effectiveBits, const Bytes& iv, const Bytes& in, Bytes& out)
{
    if (in.size() % 8 != 0 || iv.size() != 8 || key.empty())
        return false;
    const Rc2 rc2(key.data(), key.size(), effectiveBits);
    std::uint8_t chain[8];
    std::memcpy(chain, iv.data(), 8);
    out.resize(in.size());
    for (std::size_t off = 0; off < in.size(); off += 8) {
        std::uint8_t block[8];
        if (encrypt) {
            for (int i = 0; i < 8; ++i)
                block[i] = static_cast<std::uint8_t>(in[off + static_cast<std::size_t>(i)] ^ chain[i]);
            rc2.encryptBlock(block, chain);
            std::memcpy(&out[off], chain, 8);
        } else {
            rc2.decryptBlock(&in[off], block);
            for (int i = 0; i < 8; ++i)
                out[off + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(block[i] ^ chain[i]);
            std::memcpy(chain, &in[off], 8);
        }
    }
    return true;
}

bool des3Cbc(bool encrypt, const Bytes& key, const Bytes& iv, const Bytes& in, Bytes& out)
{
    if (in.size() % 8 != 0 || iv.size() != 8 || (key.size() != 24 && key.size() != 16))
        return false;
    mbedtls_des3_context ctx;
    mbedtls_des3_init(&ctx);
    int ret;
    if (key.size() == 24)
        ret = encrypt ? mbedtls_des3_set3key_enc(&ctx, key.data()) : mbedtls_des3_set3key_dec(&ctx, key.data());
    else
        ret = encrypt ? mbedtls_des3_set2key_enc(&ctx, key.data()) : mbedtls_des3_set2key_dec(&ctx, key.data());
    unsigned char ivc[8];
    std::memcpy(ivc, iv.data(), 8);
    out.resize(in.size());
    if (ret == 0 && !in.empty())
        ret = mbedtls_des3_crypt_cbc(&ctx, encrypt ? MBEDTLS_DES_ENCRYPT : MBEDTLS_DES_DECRYPT, in.size(), ivc,
                                     in.data(), out.data());
    mbedtls_des3_free(&ctx);
    return ret == 0;
}

bool aesCbcDecrypt(const Bytes& key, const Bytes& iv, const Bytes& in, Bytes& out)
{
    if (in.size() % 16 != 0 || iv.size() != 16)
        return false;
    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);
    int ret = mbedtls_aes_setkey_dec(&ctx, key.data(), static_cast<unsigned>(key.size() * 8));
    unsigned char ivc[16];
    std::memcpy(ivc, iv.data(), 16);
    out.resize(in.size());
    if (ret == 0 && !in.empty())
        ret = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_DECRYPT, in.size(), ivc, in.data(), out.data());
    mbedtls_aes_free(&ctx);
    return ret == 0;
}

struct Pkcs12Scheme {
    enum Cipher { Rc2, Des3, Rc4 } cipher;
    std::size_t keyLen;
    int effectiveBits;  // RC2 only
    const char* name;
};

std::optional<Pkcs12Scheme> pkcs12Scheme(int last)
{
    switch (last) {
    case 1: return Pkcs12Scheme{Pkcs12Scheme::Rc4, 16, 0, "pbeWithSHAAnd128BitRC4"};
    case 2: return Pkcs12Scheme{Pkcs12Scheme::Rc4, 5, 0, "pbeWithSHAAnd40BitRC4"};
    case 3: return Pkcs12Scheme{Pkcs12Scheme::Des3, 24, 0, "pbeWithSHAAnd3-KeyTripleDES-CBC"};
    case 4: return Pkcs12Scheme{Pkcs12Scheme::Des3, 16, 0, "pbeWithSHAAnd2-KeyTripleDES-CBC"};
    case 5: return Pkcs12Scheme{Pkcs12Scheme::Rc2, 16, 128, "pbeWithSHAAnd128BitRC2-CBC"};
    case 6: return Pkcs12Scheme{Pkcs12Scheme::Rc2, 5, 40, "pbeWithSHAAnd40BitRC2-CBC"};
    default: return std::nullopt;
    }
}

bool pkcs12Crypt(bool encrypt, const Pkcs12Scheme& s, const std::string& password, const Bytes& salt,
                 long iterations, const Bytes& in, Bytes& out)
{
    const Bytes pw = bmpPassword(password);
    const Bytes key = pkcs12Kdf(MBEDTLS_MD_SHA1, pw, salt, 1, iterations, s.keyLen);
    switch (s.cipher) {
    case Pkcs12Scheme::Rc4: {
        mbedtls_arc4_context ctx;
        mbedtls_arc4_init(&ctx);
        mbedtls_arc4_setup(&ctx, key.data(), static_cast<unsigned>(key.size()));
        out.resize(in.size());
        const int ret = in.empty() ? 0 : mbedtls_arc4_crypt(&ctx, in.size(), in.data(), out.data());
        mbedtls_arc4_free(&ctx);
        return ret == 0;
    }
    case Pkcs12Scheme::Des3: {
        const Bytes iv = pkcs12Kdf(MBEDTLS_MD_SHA1, pw, salt, 2, iterations, 8);
        return des3Cbc(encrypt, key, iv, encrypt ? pad(in, 8) : in, out) && (encrypt || unpad(out, 8));
    }
    case Pkcs12Scheme::Rc2: {
        const Bytes iv = pkcs12Kdf(MBEDTLS_MD_SHA1, pw, salt, 2, iterations, 8);
        return rc2Cbc(encrypt, key, s.effectiveBits, iv, encrypt ? pad(in, 8) : in, out) && (encrypt || unpad(out, 8));
    }
    }
    return false;
}

std::optional<Bytes> pbes2Decrypt(Der params, const std::string& password, const Bytes& cipherText, std::string& error)
{
    Der seq, kdf, kdfParams, enc;
    Bytes kdfOid, salt, encOid;
    long iterations = 0, keyLength = 0;
    mbedtls_md_type_t prf = MBEDTLS_MD_SHA1;
    if (!params.sequence(seq) || !seq.sequence(kdf) || !kdf.oid(kdfOid) || kdfOid != kOidPbkdf2
        || !kdf.sequence(kdfParams) || !kdfParams.octetString(salt) || !kdfParams.integer(iterations)) {
        error = "unsupported PBES2 key derivation (only PBKDF2 is supported)";
        return std::nullopt;
    }
    if (kdfParams.peekTag() == 0x02 && !kdfParams.integer(keyLength)) {
        error = "malformed PBKDF2 parameters";
        return std::nullopt;
    }
    if (kdfParams.peekTag() == 0x30) {
        Der prfSeq;
        Bytes prfOid;
        if (!kdfParams.sequence(prfSeq) || !prfSeq.oid(prfOid) || (prf = hmacFromOid(prfOid)) == MBEDTLS_MD_NONE) {
            error = "unsupported PBKDF2 hash";
            return std::nullopt;
        }
    }
    if (iterations < 1 || iterations > kMaxIterations) {
        error = "PBKDF2 iteration count out of range";
        return std::nullopt;
    }
    Bytes iv;
    if (!seq.sequence(enc) || !enc.oid(encOid) || !enc.octetString(iv)) {
        error = "malformed PBES2 encryption scheme";
        return std::nullopt;
    }
    std::size_t keyLen = 0;
    bool aes = false;
    int last = 0;
    if (hasPrefix(encOid, kOidAesCbcPrefix, last) && (last == 2 || last == 22 || last == 42)) {
        aes = true;
        keyLen = last == 2 ? 16 : last == 22 ? 24 : 32;
    } else if (encOid == kOidDesEde3Cbc) {
        keyLen = 24;
    } else {
        error = "unsupported PBES2 cipher (AES-CBC and DES-EDE3-CBC are supported)";
        return std::nullopt;
    }
    if (keyLength != 0 && static_cast<std::size_t>(keyLength) != keyLen) {
        error = "PBKDF2 key length does not match the cipher";
        return std::nullopt;
    }

    Bytes key(keyLen);
    mbedtls_md_context_t md;
    mbedtls_md_init(&md);
    int ret = mbedtls_md_setup(&md, mbedtls_md_info_from_type(prf), 1);
    if (ret == 0)
        ret = mbedtls_pkcs5_pbkdf2_hmac(&md, reinterpret_cast<const unsigned char*>(password.data()), password.size(),
                                        salt.data(), salt.size(), static_cast<unsigned>(iterations),
                                        static_cast<std::uint32_t>(keyLen), key.data());
    mbedtls_md_free(&md);
    if (ret != 0) {
        error = "PBKDF2 failed: " + mbedtlsText(ret);
        return std::nullopt;
    }
    Bytes out;
    const bool ok = aes ? aesCbcDecrypt(key, iv, cipherText, out) && unpad(out, 16)
                        : des3Cbc(false, key, iv, cipherText, out) && unpad(out, 8);
    mbedtls_platform_zeroize(key.data(), key.size());
    if (!ok) {
        error = "wrong password (decryption failed)";
        return std::nullopt;
    }
    return out;
}

}  // namespace

// ---- KDF, PBE, MAC ---------------------------------------------------------------------------------

Bytes bmpPassword(const std::string& utf8)
{
    Bytes out;
    if (utf8.empty())
        return out;
    std::size_t i = 0;
    auto put16 = [&out](std::uint32_t u) {
        out.push_back(static_cast<std::uint8_t>(u >> 8));
        out.push_back(static_cast<std::uint8_t>(u & 0xFF));
    };
    while (i < utf8.size()) {
        const auto c = static_cast<std::uint8_t>(utf8[i]);
        std::uint32_t cp = 0xFFFD;
        std::size_t n = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            cp = (c & 0x1Fu) << 6 | (static_cast<std::uint8_t>(utf8[i + 1]) & 0x3Fu);
            n = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
            cp = (c & 0x0Fu) << 12 | (static_cast<std::uint8_t>(utf8[i + 1]) & 0x3Fu) << 6
                 | (static_cast<std::uint8_t>(utf8[i + 2]) & 0x3Fu);
            n = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < utf8.size()) {
            cp = (c & 0x07u) << 18 | (static_cast<std::uint8_t>(utf8[i + 1]) & 0x3Fu) << 12
                 | (static_cast<std::uint8_t>(utf8[i + 2]) & 0x3Fu) << 6 | (static_cast<std::uint8_t>(utf8[i + 3]) & 0x3Fu);
            n = 4;
        }
        i += n;
        if (cp >= 0x10000) {  // UTF-16 surrogate pair
            cp -= 0x10000;
            put16(0xD800 | (cp >> 10));
            put16(0xDC00 | (cp & 0x3FF));
        } else {
            put16(cp);
        }
    }
    put16(0);
    return out;
}

Bytes pkcs12Kdf(int mdType, const Bytes& pw, const Bytes& salt, int id, long iterations, std::size_t outLen)
{
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(static_cast<mbedtls_md_type_t>(mdType));
    if (!info || iterations < 1)
        return {};
    const std::size_t u = mbedtls_md_get_size(info);
    const std::size_t v = (mdType == MBEDTLS_MD_SHA384 || mdType == MBEDTLS_MD_SHA512) ? 128 : 64;

    auto repeatTo = [v](const Bytes& in) {
        Bytes out;
        if (in.empty())
            return out;
        const std::size_t len = v * ((in.size() + v - 1) / v);
        out.resize(len);
        for (std::size_t i = 0; i < len; ++i)
            out[i] = in[i % in.size()];
        return out;
    };
    Bytes I = repeatTo(salt);
    const Bytes P = repeatTo(pw);
    I.insert(I.end(), P.begin(), P.end());
    const Bytes D(v, static_cast<std::uint8_t>(id));

    Bytes result;
    Bytes A(u);
    while (result.size() < outLen) {
        mbedtls_md_context_t ctx;
        mbedtls_md_init(&ctx);
        mbedtls_md_setup(&ctx, info, 0);
        mbedtls_md_starts(&ctx);
        mbedtls_md_update(&ctx, D.data(), D.size());
        mbedtls_md_update(&ctx, I.data(), I.size());
        mbedtls_md_finish(&ctx, A.data());
        for (long r = 1; r < iterations; ++r) {
            mbedtls_md_starts(&ctx);
            mbedtls_md_update(&ctx, A.data(), A.size());
            mbedtls_md_finish(&ctx, A.data());
        }
        mbedtls_md_free(&ctx);
        result.insert(result.end(), A.begin(), A.end());
        if (result.size() >= outLen)
            break;
        // I_j = (I_j + B + 1) mod 2^(8v), B = A repeated to v bytes.
        for (std::size_t j = 0; j < I.size(); j += v) {
            unsigned carry = 1;
            for (std::size_t k = v; k-- > 0;) {
                carry += I[j + k] + A[k % u];
                I[j + k] = static_cast<std::uint8_t>(carry & 0xFF);
                carry >>= 8;
            }
        }
    }
    result.resize(outLen);
    return result;
}

std::optional<Bytes> pbeDecrypt(const Bytes& algId, const std::string& password, const Bytes& cipherText,
                                std::string& error)
{
    Der top(algId), seq;
    Bytes oid;
    if (!top.sequence(seq) || !seq.oid(oid)) {
        error = "malformed encryption algorithm identifier";
        return std::nullopt;
    }
    int last = 0;
    if (hasPrefix(oid, kOidPkcs12PbePrefix, last)) {
        const auto scheme = pkcs12Scheme(last);
        Der params;
        Bytes salt;
        long iterations = 0;
        if (!scheme) {
            error = "unknown PKCS#12 encryption scheme";
            return std::nullopt;
        }
        if (!seq.sequence(params) || !params.octetString(salt) || !params.integer(iterations)) {
            error = "malformed PKCS#12 encryption parameters";
            return std::nullopt;
        }
        if (iterations < 1 || iterations > kMaxIterations) {
            error = "PKCS#12 iteration count out of range";
            return std::nullopt;
        }
        Bytes out;
        if (!pkcs12Crypt(false, *scheme, password, salt, iterations, cipherText, out)) {
            error = std::string("wrong password (") + scheme->name + " decryption failed)";
            return std::nullopt;
        }
        return out;
    }
    if (oid == kOidPbes2)
        return pbes2Decrypt(seq, password, cipherText, error);
    error = "unsupported encryption algorithm (OID " + toHex(oid) + ")";
    return std::nullopt;
}

Bytes pkcs12PbeEncrypt(int oidLast, const std::string& password, const Bytes& salt, long iterations, const Bytes& plain,
                       Bytes& algIdOut)
{
    const auto scheme = pkcs12Scheme(oidLast);
    if (!scheme)
        return {};
    Bytes oid = kOidPkcs12PbePrefix;
    oid.push_back(static_cast<std::uint8_t>(oidLast));
    algIdOut = tlv(0x30, cat({tlv(0x06, oid), tlv(0x30, cat({tlv(0x04, salt), derInteger(iterations)}))}));
    Bytes out;
    pkcs12Crypt(true, *scheme, password, salt, iterations, plain, out);
    return out;
}

Bytes pkcs12Mac(int mdType, const std::string& password, const Bytes& salt, long iterations, const Bytes& data)
{
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(static_cast<mbedtls_md_type_t>(mdType));
    if (!info)
        return {};
    const std::size_t u = mbedtls_md_get_size(info);
    const Bytes key = pkcs12Kdf(mdType, bmpPassword(password), salt, 3, iterations, u);
    Bytes mac(u);
    mbedtls_md_hmac(info, key.data(), key.size(), data.data(), data.size(), mac.data());
    return mac;
}

// ---- Shared by both import routes ------------------------------------------------------------------

namespace {

struct CrtHolder {
    mbedtls_x509_crt crt;
    CrtHolder() { mbedtls_x509_crt_init(&crt); }
    ~CrtHolder() { mbedtls_x509_crt_free(&crt); }
};
struct PkHolder {
    mbedtls_pk_context pk;
    PkHolder() { mbedtls_pk_init(&pk); }
    ~PkHolder() { mbedtls_pk_free(&pk); }
};

std::string isoDate(const mbedtls_x509_time& t)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", t.year, t.mon, t.day);
    return buf;
}

// Builds a WiiCert from a parsed certificate and key; checks they belong together and are RSA.
std::optional<WiiCert> makeWiiCert(mbedtls_x509_crt& crt, mbedtls_pk_context& key, std::string& error)
{
    if (mbedtls_pk_get_type(&key) != MBEDTLS_PK_RSA || mbedtls_pk_get_type(&crt.pk) != MBEDTLS_PK_RSA) {
        error = "the certificate's key is not RSA (a Wii certificate has a 1024-bit RSA key)";
        return std::nullopt;
    }
    if (mbedtls_pk_check_pair(&crt.pk, &key) != 0) {
        error = "the private key does not match the certificate";
        return std::nullopt;
    }
    WiiCert w;
    w.certPem = derToPem(Bytes(crt.raw.p, crt.raw.p + crt.raw.len), "CERTIFICATE");
    unsigned char buf[8192];
    const int ret = mbedtls_pk_write_key_pem(&key, buf, sizeof buf);
    if (ret != 0) {
        error = "cannot write the private key: " + mbedtlsText(ret);
        return std::nullopt;
    }
    w.keyPem = reinterpret_cast<const char*>(buf);
    mbedtls_platform_zeroize(buf, sizeof buf);
    char dn[512] = {};
    if (mbedtls_x509_dn_gets(dn, sizeof dn, &crt.subject) > 0)
        w.subject = dn;
    w.notAfter = isoDate(crt.valid_to);
    return w;
}

struct Bags {
    std::vector<Bytes> keys;   // PrivateKeyInfo DER
    std::vector<Bytes> certs;  // Certificate DER
};

bool readSafeContents(const Bytes& data, const std::string& password, Bags& bags, int depth, std::string& error)
{
    if (depth > 4) {
        error = "PKCS#12 bags nested too deeply";
        return false;
    }
    Der top(data), seq;
    if (!top.sequence(seq)) {
        error = "malformed PKCS#12 SafeContents";
        return false;
    }
    while (!seq.atEnd()) {
        Der bag, value;
        Bytes bagOid;
        if (!seq.sequence(bag) || !bag.oid(bagOid) || !bag.explicitTag(0, value)) {
            error = "malformed PKCS#12 SafeBag";
            return false;
        }
        int kind = 0;
        if (!hasPrefix(bagOid, kOidBagPrefix, kind))
            continue;  // unknown bag type: ignore
        if (kind == 1) {  // keyBag: PrivateKeyInfo
            Bytes raw;
            if (!value.element(0x30, nullptr, &raw)) {
                error = "malformed PKCS#12 key bag";
                return false;
            }
            bags.keys.push_back(std::move(raw));
        } else if (kind == 2) {  // pkcs8ShroudedKeyBag: EncryptedPrivateKeyInfo
            Der epki;
            Bytes algId, encrypted;
            if (!value.sequence(epki) || !epki.element(0x30, nullptr, &algId) || !epki.octetString(encrypted)) {
                error = "malformed PKCS#12 shrouded key bag";
                return false;
            }
            auto plain = pbeDecrypt(algId, password, encrypted, error);
            if (!plain) {
                error = "cannot decrypt the private key: " + error;
                return false;
            }
            bags.keys.push_back(std::move(*plain));
        } else if (kind == 3) {  // certBag
            Der cb, inner;
            Bytes certType, der;
            if (!value.sequence(cb) || !cb.oid(certType) || !cb.explicitTag(0, inner) || !inner.octetString(der)) {
                error = "malformed PKCS#12 certificate bag";
                return false;
            }
            if (certType == kOidX509Certificate)
                bags.certs.push_back(std::move(der));
        } else if (kind == 6) {  // safeContentsBag
            Bytes raw;
            if (!value.element(0x30, nullptr, &raw) || !readSafeContents(raw, password, bags, depth + 1, error))
                return false;
        }
    }
    return true;
}

bool verifyMac(Der& pfx, const Bytes& authSafeContent, const std::string& password, std::string& error)
{
    if (pfx.atEnd())
        return true;  // no integrity check in this file
    Der macData, digestInfo, alg;
    Bytes digestOid, digest, salt;
    long iterations = 1;
    if (!pfx.sequence(macData) || !macData.sequence(digestInfo) || !digestInfo.sequence(alg) || !alg.oid(digestOid)
        || !digestInfo.octetString(digest) || !macData.octetString(salt)) {
        error = "malformed PKCS#12 MAC";
        return false;
    }
    if (macData.peekTag() == 0x02 && !macData.integer(iterations)) {
        error = "malformed PKCS#12 MAC iteration count";
        return false;
    }
    if (iterations < 1 || iterations > kMaxIterations) {
        error = "PKCS#12 MAC iteration count out of range";
        return false;
    }
    const mbedtls_md_type_t md = digestFromOid(digestOid);
    if (md == MBEDTLS_MD_NONE) {
        error = "unsupported PKCS#12 MAC algorithm";
        return false;
    }
    if (pkcs12Mac(md, password, salt, iterations, authSafeContent) == digest)
        return true;
    // Some writers encode an empty password as two zero bytes, others as nothing.
    if (password.empty()) {
        const mbedtls_md_info_t* info = mbedtls_md_info_from_type(md);
        const Bytes key = pkcs12Kdf(md, Bytes{0, 0}, salt, 3, iterations, mbedtls_md_get_size(info));
        Bytes mac(mbedtls_md_get_size(info));
        mbedtls_md_hmac(info, key.data(), key.size(), authSafeContent.data(), authSafeContent.size(), mac.data());
        if (mac == digest)
            return true;
    }
    error = "wrong password (the file's integrity check failed)";
    return false;
}

}  // namespace

}  // namespace Tls::detail

namespace Tls {

using namespace detail;

std::optional<WiiCert> importPkcs12(const Bytes& p12, const std::string& password, std::string& error)
{
    ensureThreading();
    error.clear();
    Der top(p12), pfx, authSafe, wrapper;
    long version = 0;
    Bytes contentType, content;
    if (p12.empty()) {
        error = "the PKCS#12 file is empty";
        return std::nullopt;
    }
    if (!top.sequence(pfx) || !pfx.integer(version)) {
        error = "not a PKCS#12 file (or it uses BER indefinite lengths, which are not supported)";
        return std::nullopt;
    }
    if (version != 3) {
        error = "unsupported PKCS#12 version " + std::to_string(version);
        return std::nullopt;
    }
    if (!pfx.sequence(authSafe) || !authSafe.oid(contentType)) {
        error = "malformed PKCS#12 file";
        return std::nullopt;
    }
    if (contentType == kOidSignedData) {
        error = "public-key protected PKCS#12 files are not supported";
        return std::nullopt;
    }
    if (contentType != kOidData || !authSafe.explicitTag(0, wrapper) || !wrapper.octetString(content)) {
        error = "malformed PKCS#12 file";
        return std::nullopt;
    }
    if (!verifyMac(pfx, content, password, error))
        return std::nullopt;

    Bags bags;
    Der list(content), seq;
    if (!list.sequence(seq)) {
        error = "malformed PKCS#12 contents";
        return std::nullopt;
    }
    while (!seq.atEnd()) {
        Der ci, explicit0;
        Bytes type;
        if (!seq.sequence(ci) || !ci.oid(type) || !ci.explicitTag(0, explicit0)) {
            error = "malformed PKCS#12 contents";
            return std::nullopt;
        }
        Bytes safeContents;
        if (type == kOidData) {
            if (!explicit0.octetString(safeContents)) {
                error = "malformed PKCS#12 data";
                return std::nullopt;
            }
        } else if (type == kOidEncryptedData) {
            Der ed, eci;
            long edVersion = 0;
            Bytes innerType, algId, encrypted;
            if (!explicit0.sequence(ed) || !ed.integer(edVersion) || !ed.sequence(eci) || !eci.oid(innerType)
                || !eci.element(0x30, nullptr, &algId) || !eci.implicitOctetString(0, encrypted)) {
                error = "malformed PKCS#12 encrypted data";
                return std::nullopt;
            }
            auto plain = pbeDecrypt(algId, password, encrypted, error);
            if (!plain) {
                error = "cannot decrypt the certificates: " + error;
                return std::nullopt;
            }
            safeContents = std::move(*plain);
        } else {
            continue;  // enveloped data and others: not used by the Wii file
        }
        if (!readSafeContents(safeContents, password, bags, 0, error))
            return std::nullopt;
        mbedtls_platform_zeroize(safeContents.data(), safeContents.size());
    }

    if (bags.keys.empty()) {
        error = "the PKCS#12 file has no private key";
        return std::nullopt;
    }
    if (bags.certs.empty()) {
        error = "the PKCS#12 file has no certificate";
        return std::nullopt;
    }
    for (auto& keyDer : bags.keys) {
        PkHolder key;
        const int ret = mbedtls_pk_parse_key(&key.pk, keyDer.data(), keyDer.size(), nullptr, 0);
        mbedtls_platform_zeroize(keyDer.data(), keyDer.size());
        if (ret != 0) {
            error = "cannot read the private key: " + mbedtlsText(ret);
            return std::nullopt;
        }
        for (const auto& certDer : bags.certs) {
            CrtHolder crt;
            if (mbedtls_x509_crt_parse_der(&crt.crt, certDer.data(), certDer.size()) != 0)
                continue;
            if (mbedtls_pk_get_type(&crt.crt.pk) == mbedtls_pk_get_type(&key.pk)
                && mbedtls_pk_check_pair(&crt.crt.pk, &key.pk) == 0)
                return makeWiiCert(crt.crt, key.pk, error);
        }
    }
    error = "no certificate in the PKCS#12 file matches its private key";
    return std::nullopt;
}

std::optional<WiiCert> importPem(const std::string& certPem, const std::string& keyPem, std::string& error)
{
    ensureThreading();
    error.clear();
    CrtHolder crt;
    // mbedtls wants the terminating NUL counted for PEM input; .c_str() provides it.
    int ret = mbedtls_x509_crt_parse(&crt.crt, reinterpret_cast<const unsigned char*>(certPem.c_str()),
                                     certPem.size() + 1);
    if (ret != 0) {
        error = "cannot read the certificate: " + mbedtlsText(ret);
        return std::nullopt;
    }
    PkHolder key;
    ret = mbedtls_pk_parse_key(&key.pk, reinterpret_cast<const unsigned char*>(keyPem.c_str()), keyPem.size() + 1,
                               nullptr, 0);
    if (ret == MBEDTLS_ERR_PK_PASSWORD_REQUIRED || ret == MBEDTLS_ERR_PEM_PASSWORD_REQUIRED) {
        error = "the key file is password-protected; export it without a password (openssl rsa -in NWC.key -out NWC.key)";
        return std::nullopt;
    }
    if (ret != 0) {
        error = "cannot read the private key: " + mbedtlsText(ret);
        return std::nullopt;
    }
    return makeWiiCert(crt.crt, key.pk, error);
}

}  // namespace Tls
