// makeServerCreds: the generated certificate, checked field by field after parsing.
#include "Fixtures.hpp"

#include <mbedtls/pk.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha1.h>
#include <mbedtls/x509_crt.h>

#include <chrono>

using namespace Tls::detail;
using Tls::Bytes;

namespace {

std::int64_t daysFromCivil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const auto yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

std::int64_t toUnix(const mbedtls_x509_time& t)
{
    return daysFromCivil(t.year, static_cast<unsigned>(t.mon), static_cast<unsigned>(t.day)) * 86400 + t.hour * 3600
           + t.min * 60 + t.sec;
}

// Value of an extension (the OCTET STRING contents), empty if absent.
Bytes extension(const Bytes& certDer, const Bytes& oid)
{
    Der top(certDer), cert, tbs;
    if (!top.sequence(cert) || !cert.sequence(tbs))
        return {};
    while (!tbs.atEnd()) {
        if (tbs.peekTag() != 0xA3) {
            tbs.skip();
            continue;
        }
        Der exts, list;
        if (!tbs.explicitTag(3, exts) || !exts.sequence(list))
            return {};
        while (!list.atEnd()) {
            Der e;
            Bytes o, v;
            if (!list.sequence(e) || !e.oid(o))
                return {};
            if (e.peekTag() == 0x01)
                e.skip();
            e.octetString(v);
            if (o == oid)
                return v;
        }
    }
    return {};
}

}  // namespace

TEST(der_time)
{
    CHECK(th::str(derTime(0)) == std::string("\x17\x0d") + "700101000000Z");
    CHECK(th::str(derTime(1798000000)) == std::string("\x17\x0d") + "261223042640Z");
    CHECK(th::str(derTime(2524608000)) == std::string("\x18\x0f") + "20500101000000Z");  // GeneralizedTime from 2050
    CHECK(th::str(derTime(2524607999)) == std::string("\x17\x0d") + "491231235959Z");
}

TEST(server_creds_fields)
{
    const auto& f = fx::fakeWii();
    std::string error;
    auto creds = Tls::makeServerCreds(f.wii, error);
    CHECK_MSG(creds.has_value(), error);

    mbedtls_x509_crt chain;
    mbedtls_x509_crt_init(&chain);
    struct Free {
        mbedtls_x509_crt* c;
        ~Free() { mbedtls_x509_crt_free(c); }
    } freeChain{&chain};
    CHECK(mbedtls_x509_crt_parse(&chain, reinterpret_cast<const unsigned char*>(creds->chainPem.c_str()),
                                 creds->chainPem.size() + 1) == 0);
    const mbedtls_x509_crt& server = chain;
    CHECK(server.next != nullptr);
    const mbedtls_x509_crt& wii = *server.next;
    CHECK(wii.next == nullptr);  // exactly two certificates: server + Wii

    // Chain[1] is the Wii certificate, unchanged.
    CHECK(Bytes(wii.raw.p, wii.raw.p + wii.raw.len) == f.certDer);

    // Version, serial, signature algorithm.
    CHECK(server.version == 3);
    CHECK(server.serial.len == 20);
    CHECK((server.serial.p[0] & 0x80) == 0);
    CHECK(server.sig_md == MBEDTLS_MD_SHA1);
    CHECK(server.sig_pk == MBEDTLS_PK_RSA);

    // Issuer = the Wii subject, byte for byte (PrintableString/IA5String kept); subject = CN=*.*.* as UTF8String.
    CHECK(Bytes(server.issuer_raw.p, server.issuer_raw.p + server.issuer_raw.len) == f.subjectDer);
    CHECK(Bytes(server.subject_raw.p, server.subject_raw.p + server.subject_raw.len) == nameWithCn("*.*.*"));
    CHECK_EQ_HEX(Bytes(server.subject_raw.p, server.subject_raw.p + server.subject_raw.len),
                 "3010310e300c06035504030c052a2e2a2e2a");

    // 1024-bit RSA, e = 65537.
    CHECK(mbedtls_pk_get_type(&server.pk) == MBEDTLS_PK_RSA);
    CHECK(mbedtls_pk_get_bitlen(&server.pk) == 1024);
    mbedtls_mpi e;
    mbedtls_mpi_init(&e);
    mbedtls_rsa_export(mbedtls_pk_rsa(server.pk), nullptr, nullptr, nullptr, nullptr, &e);
    const bool e65537 = mbedtls_mpi_cmp_int(&e, 65537) == 0;
    mbedtls_mpi_free(&e);
    CHECK(e65537);

    // Ten years (3650 days), starting about now.
    const std::int64_t span = toUnix(server.valid_to) - toUnix(server.valid_from);
    CHECK_MSG(span == 3650LL * 86400, std::to_string(span));
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    CHECK(toUnix(server.valid_from) <= now && toUnix(server.valid_from) > now - 300);

    // Extensions: SKI = SHA-1 of our key, AKI = Wii SKI; nothing else (no basicConstraints, no key usage).
    const Bytes serverDer(server.raw.p, server.raw.p + server.raw.len);
    mbedtls_pk_context pub = server.pk;  // shallow copy for keyIdentifier(); not freed
    CHECK_EQ_HEX(extension(serverDer, {0x55, 0x1D, 0x0E}), "0414" + toHex(keyIdentifier(pub)));
    mbedtls_pk_context wiiPub = wii.pk;
    CHECK_EQ_HEX(extension(serverDer, {0x55, 0x1D, 0x23}), "30168014" + toHex(keyIdentifier(wiiPub)));
    CHECK(extension(serverDer, {0x55, 0x1D, 0x13}).empty());
    CHECK(server.ext_types == 0);  // mbedtls tracks basicConstraints, keyUsage, SAN...: none present

    // Signed by the Wii key, SHA-1.
    unsigned char hash[20];
    mbedtls_sha1_ret(server.tbs.p, server.tbs.len, hash);
    CHECK(mbedtls_pk_verify(const_cast<mbedtls_pk_context*>(&wii.pk), MBEDTLS_MD_SHA1, hash, sizeof hash, server.sig.p,
                            server.sig.len)
          == 0);

    // The key matches, and the server accepts the creds.
    auto ctx = Tls::ServerContext::create(*creds, error);
    CHECK_MSG(ctx != nullptr, error);
}

TEST(server_creds_are_fresh_each_time)
{
    std::string error;
    auto a = Tls::makeServerCreds(fx::fakeWii().wii, error);
    auto b = Tls::makeServerCreds(fx::fakeWii().wii, error);
    CHECK(a && b);
    CHECK(a->keyPem != b->keyPem);
    CHECK(a->chainPem != b->chainPem);
}

TEST(server_creds_bad_input)
{
    std::string error;
    CHECK(!Tls::makeServerCreds(Tls::WiiCert{}, error));
    CHECK(!error.empty());
    Tls::WiiCert mixed = fx::fakeWii().wii;
    mixed.keyPem = fx::otherCert().wii.keyPem;
    CHECK(!Tls::makeServerCreds(mixed, error));
    CHECK_MSG(error.find("does not match") != std::string::npos, error);
}

TEST(server_context_bad_input)
{
    std::string error;
    CHECK(Tls::ServerContext::create({}, error) == nullptr);
    CHECK(!error.empty());
    auto creds = Tls::makeServerCreds(fx::fakeWii().wii, error);
    CHECK(creds);
    Tls::ServerCreds wrongKey{creds->chainPem, fx::otherCert().wii.keyPem};
    CHECK(Tls::ServerContext::create(wrongKey, error) == nullptr);
    CHECK_MSG(error.find("does not match") != std::string::npos, error);
}
