// Known-answer tests: RC2 (RFC 2268, OpenSSL), the PKCS#12 KDF, PKCS#12 PBE round trips.
#include "Harness.hpp"

#include <mbedtls/md.h>

using namespace Tls::detail;
using Tls::Bytes;

namespace {

Bytes rc2Ecb(const std::string& keyHex, int bits, const std::string& plainHex)
{
    const Bytes key = fromHex(keyHex), pt = fromHex(plainHex);
    Rc2 rc2(key.data(), key.size(), bits);
    Bytes out(8);
    rc2.encryptBlock(pt.data(), out.data());
    Bytes back(8);
    rc2.decryptBlock(out.data(), back.data());
    if (back != pt)
        return {};
    return out;
}

Bytes rc2CbcEncrypt(const Bytes& key, int bits, const Bytes& iv, Bytes plain)
{
    const std::size_t n = 8 - plain.size() % 8;
    plain.insert(plain.end(), n, static_cast<std::uint8_t>(n));
    Rc2 rc2(key.data(), key.size(), bits);
    Bytes out, chain = iv;
    for (std::size_t off = 0; off < plain.size(); off += 8) {
        std::uint8_t block[8];
        for (int i = 0; i < 8; ++i)
            block[i] = static_cast<std::uint8_t>(plain[off + static_cast<std::size_t>(i)] ^ chain[static_cast<std::size_t>(i)]);
        rc2.encryptBlock(block, chain.data());
        out.insert(out.end(), chain.begin(), chain.end());
    }
    return out;
}

}  // namespace

TEST(rc2_rfc2268_vectors)
{
    // RFC 2268 section 5.
    CHECK_EQ_HEX(rc2Ecb("0000000000000000", 63, "0000000000000000"), "ebb773f993278eff");
    CHECK_EQ_HEX(rc2Ecb("ffffffffffffffff", 64, "ffffffffffffffff"), "278b27e42e2f0d49");
    CHECK_EQ_HEX(rc2Ecb("3000000000000000", 64, "1000000000000001"), "30649edf9be7d2c2");
    CHECK_EQ_HEX(rc2Ecb("88", 64, "0000000000000000"), "61a8a244adacccf0");
    CHECK_EQ_HEX(rc2Ecb("88bca90e90875a", 64, "0000000000000000"), "6ccf4308974c267f");
    CHECK_EQ_HEX(rc2Ecb("88bca90e90875a7f0f79c384627bafb2", 64, "0000000000000000"), "1a807d272bbe5db1");
    CHECK_EQ_HEX(rc2Ecb("88bca90e90875a7f0f79c384627bafb2", 128, "0000000000000000"), "2269552ab0f85ca6");
    CHECK_EQ_HEX(rc2Ecb("88bca90e90875a7f0f79c384627bafb216f80a6f85920584c42fceb0be255daf1e", 129, "0000000000000000"),
                 "5b78d3a43dfff1f1");
}

TEST(rc2_openssl_vectors)
{
    // OpenSSL 1.1.1w test/rc2test.c: 16-byte keys, 1024 effective bits.
    CHECK_EQ_HEX(rc2Ecb("00000000000000000000000000000000", 1024, "0000000000000000"), "1c198a838df028b7");
    CHECK_EQ_HEX(rc2Ecb("00000000000000000000000000000001", 1024, "0000000000000000"), "21829c78a9f9c074");
    CHECK_EQ_HEX(rc2Ecb("00000000000000000000000000000000", 1024, "ffffffffffffffff"), "13db3517d321869e");
    CHECK_EQ_HEX(rc2Ecb("000102030405060708090a0b0c0d0e0f", 1024, "0000000000000000"), "50dc0162bd757f31");
}

TEST(rc2_cbc_matches_openssl_enc)
{
    // `openssl enc -rc2-40-cbc / -rc2-cbc / -rc2-64-cbc` (OpenSSL 1.1.1w), PKCS#7 padding.
    const Bytes pt = th::bytes("PokeGiftPlus RC2 known answer!!");
    CHECK_EQ_HEX(rc2CbcEncrypt(fromHex("0102030405"), 40, fromHex("0001020304050607"), pt),
                 "8c53d0ebd71c903562256f0119e1521701dda1454e04a3153c0a0241ab044a84");
    CHECK_EQ_HEX(rc2CbcEncrypt(fromHex("000102030405060708090a0b0c0d0e0f"), 128, fromHex("0706050403020100"), pt),
                 "36e7516cc842b711d67056c6a4b9b65b9b896fe0ca515782e02dd3ba37ff534e");
    CHECK_EQ_HEX(rc2CbcEncrypt(fromHex("88bca90e90875a7f"), 64, fromHex("0000000000000000"), pt),
                 "0f69818588ddfd7cbd1b1b9634ad7295179edf47c349e079377ea363fe6e594d");
}

TEST(pkcs12_kdf_vectors)
{
    // First two: the classic published vectors; the rest from an independent Python implementation of RFC 7292 B.2.
    CHECK_EQ_HEX(pkcs12Kdf(MBEDTLS_MD_SHA1, bmpPassword("smeg"), fromHex("0A58CF64530D823F"), 1, 1, 24),
                 "8aaae6297b6cb04642ab5b077851284eb7128f1a2a7fbca3");
    CHECK_EQ_HEX(pkcs12Kdf(MBEDTLS_MD_SHA1, bmpPassword("smeg"), fromHex("0A58CF64530D823F"), 2, 1, 8),
                 "79993dfe048d3b76");
    CHECK_EQ_HEX(pkcs12Kdf(MBEDTLS_MD_SHA1, bmpPassword("queeg"), fromHex("1682C0FC5B3F7EC5"), 1, 1000, 24),
                 "483dd6e919d7de2e8e648ba8f862f3fbfbdc2bcb2c02957f");
    CHECK_EQ_HEX(pkcs12Kdf(MBEDTLS_MD_SHA1, bmpPassword("alpine"), fromHex("0A0B0C0D0E0F1011"), 3, 2048, 20),
                 "4c75422dbcd22c311ce5e4f2dbaad83f70a58868");
    CHECK_EQ_HEX(pkcs12Kdf(MBEDTLS_MD_SHA256, bmpPassword("alpine"), fromHex("0102030405060708"), 1, 2048, 32),
                 "9611ffa193106e64ba0498cfe3c1ca9b63661f12d9d6e8938dfdedd046bfedb1");
    CHECK_EQ_HEX(pkcs12Kdf(MBEDTLS_MD_SHA512, bmpPassword("p\xc3\xa4ssw\xc3\xb6rd"), fromHex("00112233445566778899"), 3, 3, 64),
                 "a1881804f47f236eacd27dc9163503af099b12cb9f1cb50f1b57e56a6b73be72"
                 "3b99fe38da4f90f3e52ed37e990707ff0f26c06546e9cea4a9d7e48469e582b9");
    CHECK_EQ_HEX(pkcs12Kdf(MBEDTLS_MD_SHA1, bmpPassword(""), fromHex("0102030405060708"), 1, 1, 40),
                 "39d3776b5e1e17a1db1cb6db5ebea05d6ea2fc0edf0c48cfac68d756dea8c4e481208f37ad6054b8");
}

TEST(bmp_password)
{
    CHECK_EQ_HEX(bmpPassword("alpine"), "0061006c00700069006e00650000");
    CHECK_EQ_HEX(bmpPassword("\xc3\xa9"), "00e90000");             // é
    CHECK_EQ_HEX(bmpPassword("\xf0\x9f\x8e\x81"), "d83cdf810000");  // U+1F381, a surrogate pair
    CHECK(bmpPassword("").empty());
}

TEST(pkcs12_pbe_round_trips)
{
    const Bytes plain = th::bytes("a PKCS#8 key would go here; any length works");
    for (int scheme : {1, 2, 3, 4, 5, 6}) {
        Bytes algId;
        const Bytes ct = pkcs12PbeEncrypt(scheme, "alpine", fromHex("0011223344556677"), 2048, plain, algId);
        CHECK(!ct.empty());
        std::string error;
        auto back = pbeDecrypt(algId, "alpine", ct, error);
        CHECK_MSG(back && *back == plain, "scheme " + std::to_string(scheme) + ": " + error);
        if (scheme != 1 && scheme != 2) {  // RC4 has no padding to catch a wrong password
            auto wrong = pbeDecrypt(algId, "alpin", ct, error);
            CHECK(!wrong || *wrong != plain);
        }
    }
}

TEST(pbe_rejects_bad_parameters)
{
    std::string error;
    CHECK(!pbeDecrypt(fromHex("3000"), "x", Bytes(16), error));
    CHECK(!error.empty());
    // pbeWithSHAAnd40BitRC2-CBC with an absurd iteration count.
    Bytes algId = tlv(0x30, cat({derOid({0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x0C, 0x01, 0x06}),
                                 tlv(0x30, cat({tlv(0x04, Bytes(8)), derInteger(2000000000L)}))}));
    CHECK(!pbeDecrypt(algId, "x", Bytes(16), error));
    CHECK_MSG(error.find("iteration") != std::string::npos, error);
    // Unknown OID.
    algId = tlv(0x30, cat({derOid({0x2A, 0x03}), Bytes{0x05, 0x00}}));
    CHECK(!pbeDecrypt(algId, "x", Bytes(16), error));
    CHECK_MSG(error.find("unsupported") != std::string::npos, error);
}

TEST(der_reader_bounds)
{
    // Lengths that point past the end, indefinite lengths, and high tags are refused, never read.
    for (const char* hex : {"30", "3005", "3080", "30820100", "3f00", "0484ffffffff00"}) {
        const Bytes b = fromHex(hex);
        Der d(b), inner;
        CHECK_MSG(!d.sequence(inner), hex);
    }
    for (const char* hex : {"0484ffffffff00", "2405040300", "24030480", "2400"}) {
        const Bytes b = fromHex(hex);
        Der d(b);
        Bytes out;
        CHECK_MSG(!d.octetString(out) || std::string(hex) == "2400", hex);
    }
    Bytes nested = fromHex("2408040201020402030400");  // constructed OCTET STRING: 01 02 03 04 (trailing 00 ignored)
    Der d(nested.data(), nested.size() - 1);
    Bytes out;
    CHECK(d.octetString(out));
    CHECK_EQ_HEX(out, "01020304");
}
