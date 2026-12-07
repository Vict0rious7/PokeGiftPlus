// Server certificate generation (nds-constrain't): a fresh 1024-bit RSA key, CN=*.*.*, signed with SHA-1 by the
// user's Wii NWC certificate, whose subject becomes the issuer byte for byte.
// Field for field it matches what NDS-mystery-gift/certs/make-certs.sh gets from `openssl x509 -req` (OpenSSL 3):
// v3, 20-byte random serial, sha1WithRSAEncryption, issuer = Wii subject, 10 years from now, subject CN=*.*.*
// (UTF8String), SKI = SHA-1 of the key, AKI = keyid of the Wii certificate. No other extension.
#include "TlsInternal.hpp"

#include <mbedtls/pk.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha1.h>
#include <mbedtls/x509_crt.h>

#include <chrono>
#include <cstdio>
#include <cstring>

namespace Tls::detail {

namespace {

const Bytes kOidSha1WithRsa = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x05};
const Bytes kOidSki = {0x55, 0x1D, 0x0E};
const Bytes kOidAki = {0x55, 0x1D, 0x23};
const Bytes kOidBasicConstraints = {0x55, 0x1D, 0x13};
const Bytes kOidCn = {0x55, 0x04, 0x03};

constexpr std::int64_t kValiditySeconds = 3650LL * 24 * 3600;  // `-days 3650`

// Civil date from days since 1970-01-01 (H. Hinnant's algorithm): no gmtime, no 2038 problem.
void civilFromDays(std::int64_t z, int& y, unsigned& m, unsigned& d)
{
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const auto doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y = static_cast<int>(yoe + era * 400 + (m <= 2));
}

Bytes sha1WithRsaAlgId()
{
    return tlv(0x30, cat({tlv(0x06, kOidSha1WithRsa), Bytes{0x05, 0x00}}));
}

struct PkHolder {
    mbedtls_pk_context pk;
    PkHolder() { mbedtls_pk_init(&pk); }
    ~PkHolder() { mbedtls_pk_free(&pk); }
};
struct CrtHolder {
    mbedtls_x509_crt crt;
    CrtHolder() { mbedtls_x509_crt_init(&crt); }
    ~CrtHolder() { mbedtls_x509_crt_free(&crt); }
};

// subjectKeyIdentifier extension value of a certificate, if it has one.
Bytes findSubjectKeyId(const Bytes& certDer)
{
    Der top(certDer), cert, tbs;
    if (!top.sequence(cert) || !cert.sequence(tbs))
        return {};
    while (!tbs.atEnd()) {
        if (tbs.peekTag() != 0xA3) {
            if (!tbs.skip())
                return {};
            continue;
        }
        Der exts, list;
        if (!tbs.explicitTag(3, exts) || !exts.sequence(list))
            return {};
        while (!list.atEnd()) {
            Der ext;
            Bytes oid, value;
            if (!list.sequence(ext) || !ext.oid(oid))
                return {};
            if (ext.peekTag() == 0x01)
                ext.skip();  // critical flag
            if (!ext.octetString(value))
                return {};
            if (oid == kOidSki) {
                Der v(value);
                Bytes id;
                return v.octetString(id) ? id : Bytes{};
            }
        }
    }
    return {};
}

}  // namespace

Bytes derTime(std::int64_t t)
{
    const std::int64_t days = (t >= 0 ? t : t - 86399) / 86400;
    const std::int64_t secs = t - days * 86400;
    int y = 0;
    unsigned mo = 0, d = 0;
    civilFromDays(days, y, mo, d);
    const auto hh = static_cast<unsigned>(secs / 3600), mm = static_cast<unsigned>(secs / 60 % 60),
               ss = static_cast<unsigned>(secs % 60);
    char buf[32];
    if (y >= 1950 && y < 2050) {
        std::snprintf(buf, sizeof buf, "%02d%02u%02u%02u%02u%02uZ", y % 100, mo, d, hh, mm, ss);
        return tlv(0x17, Bytes(buf, buf + 13));
    }
    std::snprintf(buf, sizeof buf, "%04d%02u%02u%02u%02u%02uZ", y, mo, d, hh, mm, ss);
    return tlv(0x18, Bytes(buf, buf + 15));
}

Bytes nameWithCn(const std::string& cn)
{
    const Bytes atv = tlv(0x30, cat({tlv(0x06, kOidCn), tlv(0x0C, Bytes(cn.begin(), cn.end()))}));
    return tlv(0x30, tlv(0x31, atv));
}

Bytes keyIdentifier(mbedtls_pk_context& key)
{
    unsigned char buf[2048];
    const int n = mbedtls_pk_write_pubkey_der(&key, buf, sizeof buf);
    if (n <= 0)
        return {};
    Der spki(buf + sizeof buf - n, static_cast<std::size_t>(n)), seq, bits;
    if (!spki.sequence(seq) || !seq.skip() || !seq.element(0x03, &bits) || bits.remaining() < 1)
        return {};
    Bytes id(20);
    mbedtls_sha1_ret(bits.pos() + 1, bits.remaining() - 1, id.data());
    return id;
}

bool generateRsa(mbedtls_pk_context& key, unsigned bits, std::string& error)
{
    ensureThreading();
    int ret = mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA));
    if (ret == 0)
        ret = mbedtls_rsa_gen_key(mbedtls_pk_rsa(key), osRandom, nullptr, bits, 65537);
    if (ret != 0) {
        error = "cannot generate the RSA key: " + mbedtlsText(ret);
        return false;
    }
    return true;
}

std::string keyToPem(mbedtls_pk_context& key)
{
    unsigned char buf[8192];
    if (mbedtls_pk_write_key_pem(&key, buf, sizeof buf) != 0)
        return {};
    std::string pem(reinterpret_cast<const char*>(buf));
    mbedtls_platform_zeroize(buf, sizeof buf);
    return pem;
}

std::optional<Bytes> buildCertificate(const CertSpec& spec, mbedtls_pk_context& subjectKey,
                                      mbedtls_pk_context& issuerKey, std::string& error)
{
    ensureThreading();
    unsigned char pub[2048];
    const int pubLen = mbedtls_pk_write_pubkey_der(&subjectKey, pub, sizeof pub);
    if (pubLen <= 0) {
        error = "cannot encode the public key: " + mbedtlsText(pubLen);
        return std::nullopt;
    }
    const Bytes spki(pub + sizeof pub - pubLen, pub + sizeof pub);

    Bytes extensions;
    if (spec.caBasicConstraints) {
        extensions = cat({extensions,
                          tlv(0x30, cat({tlv(0x06, kOidBasicConstraints), Bytes{0x01, 0x01, 0xFF},
                                         tlv(0x04, tlv(0x30, Bytes{0x01, 0x01, 0xFF}))}))});
    }
    if (!spec.subjectKeyId.empty())
        extensions = cat({extensions, tlv(0x30, cat({tlv(0x06, kOidSki), tlv(0x04, tlv(0x04, spec.subjectKeyId))}))});
    if (!spec.authorityKeyId.empty())
        extensions = cat({extensions,
                          tlv(0x30, cat({tlv(0x06, kOidAki), tlv(0x04, tlv(0x30, tlv(0x80, spec.authorityKeyId)))}))});

    Bytes tbsContent = cat({Bytes{0xA0, 0x03, 0x02, 0x01, 0x02},  // version v3
                            derInteger(spec.serial), sha1WithRsaAlgId(), spec.issuerDer,
                            tlv(0x30, cat({derTime(spec.notBefore), derTime(spec.notAfter)})), spec.subjectDer, spki});
    if (!extensions.empty())
        tbsContent = cat({tbsContent, tlv(0xA3, tlv(0x30, extensions))});
    const Bytes tbs = tlv(0x30, tbsContent);

    unsigned char hash[20];
    mbedtls_sha1_ret(tbs.data(), tbs.size(), hash);
    unsigned char sig[MBEDTLS_PK_SIGNATURE_MAX_SIZE];
    std::size_t sigLen = 0;
    const int ret = mbedtls_pk_sign(&issuerKey, MBEDTLS_MD_SHA1, hash, sizeof hash, sig, &sigLen, osRandom, nullptr);
    if (ret != 0) {
        error = "cannot sign the certificate: " + mbedtlsText(ret);
        return std::nullopt;
    }
    Bytes bitString(sigLen + 1, 0x00);  // leading 0: no unused bits
    std::memcpy(bitString.data() + 1, sig, sigLen);
    return tlv(0x30, cat({tbs, sha1WithRsaAlgId(), tlv(0x03, bitString)}));
}

}  // namespace Tls::detail

namespace Tls {

using namespace detail;

std::optional<ServerCreds> makeServerCreds(const WiiCert& wii, std::string& error)
{
    ensureThreading();
    error.clear();
    CrtHolder wiiCrt;
    int ret = mbedtls_x509_crt_parse(&wiiCrt.crt, reinterpret_cast<const unsigned char*>(wii.certPem.c_str()),
                                     wii.certPem.size() + 1);
    if (ret != 0) {
        error = "cannot read the Wii certificate: " + mbedtlsText(ret);
        return std::nullopt;
    }
    PkHolder wiiKey;
    ret = mbedtls_pk_parse_key(&wiiKey.pk, reinterpret_cast<const unsigned char*>(wii.keyPem.c_str()),
                               wii.keyPem.size() + 1, nullptr, 0);
    if (ret != 0) {
        error = "cannot read the Wii private key: " + mbedtlsText(ret);
        return std::nullopt;
    }
    if (mbedtls_pk_get_type(&wiiKey.pk) != MBEDTLS_PK_RSA || mbedtls_pk_check_pair(&wiiCrt.crt.pk, &wiiKey.pk) != 0) {
        error = "the Wii private key does not match its certificate";
        return std::nullopt;
    }

    PkHolder key;
    if (!generateRsa(key.pk, 1024, error))
        return std::nullopt;

    const Bytes wiiDer(wiiCrt.crt.raw.p, wiiCrt.crt.raw.p + wiiCrt.crt.raw.len);
    CertSpec spec;
    spec.serial.resize(20);
    osRandom(nullptr, spec.serial.data(), spec.serial.size());
    spec.serial[0] = static_cast<std::uint8_t>((spec.serial[0] & 0x7F) | 0x01);  // positive, 20 bytes long
    spec.issuerDer.assign(wiiCrt.crt.subject_raw.p, wiiCrt.crt.subject_raw.p + wiiCrt.crt.subject_raw.len);
    spec.subjectDer = nameWithCn("*.*.*");
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    spec.notBefore = now;
    spec.notAfter = now + kValiditySeconds;
    spec.subjectKeyId = keyIdentifier(key.pk);
    spec.authorityKeyId = findSubjectKeyId(wiiDer);
    if (spec.authorityKeyId.empty())
        spec.authorityKeyId = keyIdentifier(wiiKey.pk);

    auto der = buildCertificate(spec, key.pk, wiiKey.pk, error);
    if (!der)
        return std::nullopt;

    ServerCreds creds;
    creds.chainPem = derToPem(*der, "CERTIFICATE") + derToPem(wiiDer, "CERTIFICATE");
    creds.keyPem = keyToPem(key.pk);
    if (creds.keyPem.empty()) {
        error = "cannot write the server key";
        return std::nullopt;
    }
    return creds;
}

}  // namespace Tls
