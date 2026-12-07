#include "Fixtures.hpp"

#include <mbedtls/pk.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace Tls::detail;
using Tls::Bytes;

namespace fx {

namespace {

Bytes attr(std::initializer_list<std::uint8_t> oid, int stringTag, const std::string& value)
{
    return tlv(0x31, tlv(0x30, cat({derOid(oid), tlv(stringTag, Bytes(value.begin(), value.end()))})));
}

Bytes pkcs8(mbedtls_pk_context& key)
{
    unsigned char buf[4096];
    const int n = mbedtls_pk_write_key_der(&key, buf, sizeof buf);  // PKCS#1 RSAPrivateKey
    const Bytes pkcs1(buf + sizeof buf - n, buf + sizeof buf);
    const Bytes rsaAlg = tlv(0x30, cat({derOid({0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01}), Bytes{0x05, 0x00}}));
    return tlv(0x30, cat({derInteger(0L), rsaAlg, tlv(0x04, pkcs1)}));
}

std::int64_t nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

FakeWii make(const std::string& cn)
{
    FakeWii f;
    mbedtls_pk_context caKey, key;
    mbedtls_pk_init(&caKey);
    mbedtls_pk_init(&key);
    std::string error;
    generateRsa(caKey, 1024, error);
    generateRsa(key, 1024, error);

    const Bytes caName = tlv(0x30, cat({attr({0x55, 0x04, 0x06}, 0x13, "US"), attr({0x55, 0x04, 0x0A}, 0x13, "Test CA Inc"),
                                        attr({0x55, 0x04, 0x03}, 0x13, "Fake Test CA")}));
    f.subjectDer = tlv(0x30, cat({attr({0x55, 0x04, 0x06}, 0x13, "US"), attr({0x55, 0x04, 0x08}, 0x13, "Washington"),
                                  attr({0x55, 0x04, 0x07}, 0x13, "Redmond"),
                                  attr({0x55, 0x04, 0x0A}, 0x13, "Throwaway Test Certificates Inc."),
                                  attr({0x55, 0x04, 0x03}, 0x13, cn),
                                  attr({0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x09, 0x01}, 0x16, "test@example.invalid")}));
    const std::int64_t now = nowSeconds();

    CertSpec ca;
    ca.serial = {0x01};
    ca.issuerDer = caName;
    ca.subjectDer = caName;
    ca.notBefore = now - 86400;
    ca.notAfter = now + 20LL * 365 * 86400;
    ca.subjectKeyId = keyIdentifier(caKey);
    ca.caBasicConstraints = true;
    auto caDer = buildCertificate(ca, caKey, caKey, error);
    if (!caDer) {
        std::printf("FIXTURE ERROR (CA): %s\n", error.c_str());
        std::abort();
    }
    f.caCertDer = *caDer;

    CertSpec w;
    w.serial = {0x1A};
    w.issuerDer = caName;
    w.subjectDer = f.subjectDer;
    w.notBefore = now - 86400;
    w.notAfter = 2098802079;  // 2036-07-04T16:34:39Z, like the real one
    w.subjectKeyId = keyIdentifier(key);
    w.authorityKeyId = ca.subjectKeyId;
    auto wDer = buildCertificate(w, key, caKey, error);
    if (!wDer) {
        std::printf("FIXTURE ERROR (Wii): %s\n", error.c_str());
        std::abort();
    }
    f.certDer = *wDer;
    f.keyPkcs8Der = pkcs8(key);

    auto wii = Tls::importPem(derToPem(f.certDer, "CERTIFICATE"), keyToPem(key), error);
    if (!wii) {
        std::printf("FIXTURE ERROR (importPem): %s\n", error.c_str());
        std::abort();
    }
    f.wii = *wii;
    mbedtls_pk_free(&caKey);
    mbedtls_pk_free(&key);
    return f;
}

const Bytes kData = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x07, 0x01};
const Bytes kEncryptedData = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x07, 0x06};

Bytes bagOid(std::uint8_t kind)
{
    return tlv(0x06, Bytes{0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x0C, 0x0A, 0x01, kind});
}

Bytes localKeyId()
{
    return tlv(0x31, tlv(0x30, cat({derOid({0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x09, 0x15}),
                                    tlv(0x31, tlv(0x04, fromHex("0102030405060708090a0b0c0d0e0f1011121314")))})));
}

Bytes certBag(const Bytes& der, bool withId)
{
    const Bytes value = tlv(0x30, cat({derOid({0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x09, 0x16, 0x01}),
                                       tlv(0xA0, tlv(0x04, der))}));
    return tlv(0x30, cat({bagOid(3), tlv(0xA0, value), withId ? localKeyId() : Bytes{}}));
}

}  // namespace

const FakeWii& fakeWii()
{
    static const FakeWii f = make("Fake Wii NWC Test 1");
    return f;
}

const FakeWii& otherCert()
{
    static const FakeWii f = make("Some Other Certificate");
    return f;
}

Bytes buildP12(const FakeWii& f, const P12Options& o, const Bytes* keyOverride)
{
    const Bytes& keyDer = keyOverride ? *keyOverride : f.keyPkcs8Der;
    // Certificates: one encryptedData ContentInfo (RC2-40 in the Wii file).
    Bytes certs = certBag(f.certDer, true);
    if (o.extraCaFirst)
        certs = cat({certBag(fakeWii().caCertDer, false), certs});
    const Bytes certSafe = tlv(0x30, certs);
    Bytes certAlg;
    const Bytes certCipher = pkcs12PbeEncrypt(o.certScheme, o.password, fromHex("1122334455667788"), o.iterations, certSafe, certAlg);
    const Bytes encryptedData =
        tlv(0x30, cat({derInteger(0L), tlv(0x30, cat({tlv(0x06, kData), certAlg, tlv(0x80, certCipher)}))}));
    const Bytes ci1 = tlv(0x30, cat({tlv(0x06, kEncryptedData), tlv(0xA0, encryptedData)}));

    // Key: one data ContentInfo holding a pkcs8ShroudedKeyBag (3DES in the Wii file).
    Bytes keyBag;
    if (o.plainKeyBag) {
        keyBag = tlv(0x30, cat({bagOid(1), tlv(0xA0, keyDer), localKeyId()}));
    } else {
        Bytes keyAlg;
        const Bytes keyCipher = pkcs12PbeEncrypt(o.keyScheme, o.password, fromHex("8877665544332211"), o.iterations, keyDer, keyAlg);
        keyBag = tlv(0x30, cat({bagOid(2), tlv(0xA0, tlv(0x30, cat({keyAlg, tlv(0x04, keyCipher)}))), localKeyId()}));
    }
    const Bytes ci2 = tlv(0x30, cat({tlv(0x06, kData), tlv(0xA0, tlv(0x04, tlv(0x30, keyBag)))}));

    const Bytes authSafe = tlv(0x30, cat({ci1, ci2}));
    Bytes pfx = cat({derInteger(3L), tlv(0x30, cat({tlv(0x06, kData), tlv(0xA0, tlv(0x04, authSafe))}))});
    if (o.withMac) {
        const Bytes salt = fromHex("0a0b0c0d0e0f1011");
        const Bytes mac = pkcs12Mac(o.macMd, o.password, salt, o.iterations, authSafe);
        Bytes mdOid = o.macMd == MBEDTLS_MD_SHA1 ? Bytes{0x2B, 0x0E, 0x03, 0x02, 0x1A}
                                                 : Bytes{0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01};
        const Bytes digestInfo = tlv(0x30, cat({tlv(0x30, cat({tlv(0x06, mdOid), Bytes{0x05, 0x00}})), tlv(0x04, mac)}));
        pfx = cat({pfx, tlv(0x30, cat({digestInfo, tlv(0x04, salt), derInteger(o.iterations)}))});
    }
    return tlv(0x30, pfx);
}

}  // namespace fx
