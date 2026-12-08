// Throwaway certificates and PKCS#12 files made at test time. Nothing here is a real Nintendo credential.
#pragma once

#include "Harness.hpp"

#include <mbedtls/md.h>

namespace fx {

struct FakeWii {
    Tls::WiiCert wii;      // via importPem, like the app would get it
    Tls::Bytes certDer;
    Tls::Bytes keyPkcs8Der;
    Tls::Bytes subjectDer;  // PrintableString / IA5String attributes, like the real Wii certificate
    Tls::Bytes caCertDer;   // the fake "Nintendo CA" that signed it
};

// A fake CA and a Wii-like certificate signed by it (1024-bit RSA, SHA-1, SKI). Made once per process.
const FakeWii& fakeWii();

// A second, unrelated certificate + key (for mismatch tests).
const FakeWii& otherCert();

struct P12Options {
    std::string password = "alpine";
    int certScheme = 6;   // pbeWithSHAAnd40BitRC2-CBC, like the Wii file
    int keyScheme = 3;    // pbeWithSHAAnd3-KeyTripleDES-CBC
    long iterations = 2048;
    bool withMac = true;
    int macMd = MBEDTLS_MD_SHA1;
    bool extraCaFirst = false;  // put the CA certificate before the Wii one
    bool plainKeyBag = false;   // unencrypted keyBag instead of a shrouded one
};
// Builds a PKCS#12 file shaped like WII_NWC_1_CERT.p12 (OpenSSL layout) from the given certificate and key.
Tls::Bytes buildP12(const FakeWii& f, const P12Options& o = {}, const Tls::Bytes* keyOverride = nullptr);

}  // namespace fx
