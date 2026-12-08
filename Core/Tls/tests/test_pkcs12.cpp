// PKCS#12 and PEM import, on throwaway files made at test time.
#include "Fixtures.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

using namespace Tls::detail;
using Tls::Bytes;

TEST(fixture_is_sane)
{
    const auto& f = fx::fakeWii();
    CHECK(!f.wii.certPem.empty());
    CHECK(!f.wii.keyPem.empty());
    CHECK_MSG(f.wii.subject.find("CN=Fake Wii NWC Test 1") != std::string::npos, f.wii.subject);
    CHECK(f.wii.notAfter == "2036-07-04");
}

TEST(import_wii_shaped_p12)
{
    const auto& f = fx::fakeWii();
    std::string error;
    auto w = Tls::importPkcs12(fx::buildP12(f), "alpine", error);
    CHECK_MSG(w.has_value(), error);
    CHECK(w->certPem == f.wii.certPem);
    CHECK(w->subject == f.wii.subject);
    CHECK(w->notAfter == "2036-07-04");
    // The key we got back is the certificate's key.
    auto again = Tls::importPem(w->certPem, w->keyPem, error);
    CHECK_MSG(again.has_value(), error);
}

TEST(import_p12_all_legacy_schemes)
{
    const auto& f = fx::fakeWii();
    for (int certScheme : {1, 2, 3, 4, 5, 6}) {
        for (int keyScheme : {3, 4, 6}) {
            fx::P12Options o;
            o.certScheme = certScheme;
            o.keyScheme = keyScheme;
            o.iterations = 1;
            std::string error;
            auto w = Tls::importPkcs12(fx::buildP12(f, o), "alpine", error);
            CHECK_MSG(w && w->certPem == f.wii.certPem,
                      "cert " + std::to_string(certScheme) + " key " + std::to_string(keyScheme) + ": " + error);
        }
    }
}

TEST(import_p12_variants)
{
    const auto& f = fx::fakeWii();
    std::string error;
    fx::P12Options o;
    o.extraCaFirst = true;  // the CA certificate comes first: the key decides which one is ours
    auto w = Tls::importPkcs12(fx::buildP12(f, o), "alpine", error);
    CHECK_MSG(w && w->certPem == f.wii.certPem, error);

    o = {};
    o.plainKeyBag = true;
    w = Tls::importPkcs12(fx::buildP12(f, o), "alpine", error);
    CHECK_MSG(w && w->certPem == f.wii.certPem, error);

    o = {};
    o.macMd = MBEDTLS_MD_SHA256;
    w = Tls::importPkcs12(fx::buildP12(f, o), "alpine", error);
    CHECK_MSG(w.has_value(), error);

    o = {};
    o.password = "p\xc3\xa4ss w\xc3\xb6rd";  // non-ASCII password
    w = Tls::importPkcs12(fx::buildP12(f, o), o.password, error);
    CHECK_MSG(w.has_value(), error);

    o = {};
    o.password = "";
    w = Tls::importPkcs12(fx::buildP12(f, o), "", error);
    CHECK_MSG(w.has_value(), error);
}

TEST(import_p12_wrong_password)
{
    const auto& f = fx::fakeWii();
    std::string error;
    CHECK(!Tls::importPkcs12(fx::buildP12(f), "Alpine", error));
    CHECK_MSG(error.find("wrong password") != std::string::npos, error);

    fx::P12Options o;
    o.withMac = false;  // without a MAC the padding check catches it
    CHECK(!Tls::importPkcs12(fx::buildP12(f, o), "Alpine", error));
    CHECK_MSG(error.find("wrong password") != std::string::npos, error);
}

TEST(import_p12_key_without_matching_certificate)
{
    const Bytes otherKey = fx::otherCert().keyPkcs8Der;
    std::string error;
    CHECK(!Tls::importPkcs12(fx::buildP12(fx::fakeWii(), {}, &otherKey), "alpine", error));
    CHECK_MSG(error.find("matches") != std::string::npos, error);
}

TEST(import_p12_malformed_never_crashes)
{
    std::string error;
    CHECK(!Tls::importPkcs12({}, "alpine", error));
    CHECK(error.find("empty") != std::string::npos);
    CHECK(!Tls::importPkcs12(th::bytes("-----BEGIN CERTIFICATE-----"), "alpine", error));
    CHECK(!error.empty());

    fx::P12Options o;
    o.iterations = 1;  // keep it fast
    o.withMac = false;
    const Bytes good = fx::buildP12(fx::fakeWii(), o);
    for (std::size_t n = 0; n < good.size(); n += (n < 64 ? 1 : 7)) {  // every truncation
        const Bytes cut(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n));
        error.clear();
        CHECK_MSG(!Tls::importPkcs12(cut, "alpine", error) && !error.empty(), "truncated at " + std::to_string(n));
    }
    std::uint32_t seed = 12345;
    for (int i = 0; i < 400; ++i) {  // random byte flips: must fail cleanly or (rarely) still import
        Bytes bad = good;
        for (int k = 0; k < 3; ++k) {
            seed = seed * 1103515245u + 12345u;
            bad[(seed >> 8) % bad.size()] ^= static_cast<std::uint8_t>(1u << ((seed >> 4) & 7));
        }
        error.clear();
        if (!Tls::importPkcs12(bad, "alpine", error))
            CHECK(!error.empty());
    }
}

TEST(import_pem_pair)
{
    const auto& f = fx::fakeWii();
    std::string error;
    auto w = Tls::importPem(f.wii.certPem, f.wii.keyPem, error);
    CHECK_MSG(w.has_value(), error);
    CHECK(w->subject == f.wii.subject);

    CHECK(!Tls::importPem(f.wii.certPem, fx::otherCert().wii.keyPem, error));
    CHECK_MSG(error.find("does not match") != std::string::npos, error);
    CHECK(!Tls::importPem("not a certificate", f.wii.keyPem, error));
    CHECK_MSG(error.find("certificate") != std::string::npos, error);
    CHECK(!Tls::importPem(f.wii.certPem, "not a key", error));
    CHECK_MSG(error.find("key") != std::string::npos, error);
    // PKCS#8 "BEGIN PRIVATE KEY", as `openssl rsa` (3.x) writes it.
    w = Tls::importPem(f.wii.certPem, derToPem(f.keyPkcs8Der, "PRIVATE KEY"), error);
    CHECK_MSG(w.has_value(), error);
}

// p12 files written by the OpenSSL CLI in the ctest fixture (make_test_p12.cmake). Skipped when openssl is absent.
TEST(import_p12_written_by_openssl)
{
    const char* dir = std::getenv("POKEGIFTPLUS_TLS_P12_DIR");
    if (!dir || !*dir) {
        std::printf("    SKIP: POKEGIFTPLUS_TLS_P12_DIR not set (no openssl at configure time)\n");
        return;
    }
    int found = 0;
    for (const char* name : {"legacy-rc2-3des.p12", "openssl-default.p12"}) {
        std::ifstream in(std::string(dir) + "/" + name, std::ios::binary);
        if (!in) {
            std::printf("    note: %s not generated\n", name);
            continue;
        }
        std::stringstream ss;
        ss << in.rdbuf();
        const std::string s = ss.str();
        std::string error;
        auto w = Tls::importPkcs12(Bytes(s.begin(), s.end()), "alpine", error);
        CHECK_MSG(w.has_value(), std::string(name) + ": " + error);
        CHECK_MSG(w->subject.find("CN=Throwaway Wii-like Test") != std::string::npos, w->subject);
        auto creds = Tls::makeServerCreds(*w, error);
        CHECK_MSG(creds.has_value(), error);
        ++found;
        std::printf("    %s: ok (%s)\n", name, w->subject.c_str());
    }
    CHECK_MSG(found > 0, "no p12 file found in POKEGIFTPLUS_TLS_P12_DIR");
}
