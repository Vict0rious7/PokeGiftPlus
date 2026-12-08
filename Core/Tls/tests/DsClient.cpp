#include "DsClient.hpp"

#include <mbedtls/md5.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha1.h>
#include <mbedtls/x509_crt.h>

#include <cstring>

using namespace Tls::detail;
using Tls::Bytes;

namespace ds {

namespace {

Bytes md5(const Bytes& in)
{
    Bytes out(16);
    mbedtls_md5_ret(in.data(), in.size(), out.data());
    return out;
}

Bytes sha1(const Bytes& in)
{
    Bytes out(20);
    mbedtls_sha1_ret(in.data(), in.size(), out.data());
    return out;
}

// SSL 3.0 key derivation: MD5(secret + SHA1(label + secret + seed)) blocks, labels "A", "BB", "CCC"...
Bytes ssl3Prf(const Bytes& secret, const Bytes& seed, std::size_t n)
{
    Bytes out;
    for (int i = 0; out.size() < n; ++i) {
        const Bytes label(static_cast<std::size_t>(i + 1), static_cast<std::uint8_t>('A' + i));
        const Bytes inner = sha1(cat({label, secret, seed}));
        const Bytes block = md5(cat({secret, inner}));
        out.insert(out.end(), block.begin(), block.end());
    }
    out.resize(n);
    return out;
}

}  // namespace

DsClient::DsClient(std::vector<std::uint16_t> suites) : suites_(std::move(suites)) {}
DsClient::~DsClient()
{
    if (clientRc4_)
        mbedtls_arc4_free(clientRc4_.get());
    if (serverRc4_)
        mbedtls_arc4_free(serverRc4_.get());
}

Bytes DsClient::record(std::uint8_t type, const Bytes& body)
{
    return cat({Bytes{type, 0x03, 0x00, static_cast<std::uint8_t>(body.size() >> 8), static_cast<std::uint8_t>(body.size())},
                body});
}

Bytes DsClient::clientHello()
{
    clientRandom_.resize(32);
    osRandom(nullptr, clientRandom_.data(), 32);
    Bytes body = {0x03, 0x00};
    body.insert(body.end(), clientRandom_.begin(), clientRandom_.end());
    body.push_back(0x00);  // no session id
    body.push_back(static_cast<std::uint8_t>(suites_.size() * 2 >> 8));
    body.push_back(static_cast<std::uint8_t>(suites_.size() * 2));
    for (auto s : suites_) {
        body.push_back(static_cast<std::uint8_t>(s >> 8));
        body.push_back(static_cast<std::uint8_t>(s));
    }
    body.push_back(0x01);  // one compression method: null
    body.push_back(0x00);
    const Bytes msg = cat({Bytes{0x01, 0x00, static_cast<std::uint8_t>(body.size() >> 8), static_cast<std::uint8_t>(body.size())},
                           body});
    transcript_ = msg;
    return record(22, msg);
}

bool DsClient::nextRecord(Record& r)
{
    if (pending_.size() < 5)
        return false;
    const std::size_t len = static_cast<std::size_t>(pending_[3] << 8 | pending_[4]);
    if (pending_.size() < 5 + len)
        return false;
    r.type = pending_[0];
    r.body.assign(pending_.begin() + 5, pending_.begin() + 5 + static_cast<std::ptrdiff_t>(len));
    if (pending_[1] != 3 || pending_[2] != 0)
        error = "record version is not SSL 3.0";
    pending_.erase(pending_.begin(), pending_.begin() + 5 + static_cast<std::ptrdiff_t>(len));
    if (serverEncrypting_) {
        Bytes plain(r.body.size());
        if (!r.body.empty())
            mbedtls_arc4_crypt(serverRc4_.get(), r.body.size(), r.body.data(), plain.data());
        const std::size_t ml = serverMac_.size();
        if (plain.size() < ml) {
            error = "record shorter than its MAC";
            r.type = 0;
            return true;
        }
        const Bytes content(plain.begin(), plain.end() - static_cast<std::ptrdiff_t>(ml));
        const Bytes got(plain.end() - static_cast<std::ptrdiff_t>(ml), plain.end());
        if (mac(false, serverSeq_++, r.type, content) != got) {
            error = "server record MAC mismatch";
            r.type = 0;
            return true;
        }
        r.body = content;
    }
    return true;
}

bool DsClient::takeHandshake(Bytes& msg)
{
    if (hsBuf_.size() < 4)
        return false;
    const std::size_t len = static_cast<std::size_t>(hsBuf_[1] << 16 | hsBuf_[2] << 8 | hsBuf_[3]);
    if (hsBuf_.size() < 4 + len)
        return false;
    msg.assign(hsBuf_.begin(), hsBuf_.begin() + 4 + static_cast<std::ptrdiff_t>(len));
    hsBuf_.erase(hsBuf_.begin(), hsBuf_.begin() + 4 + static_cast<std::ptrdiff_t>(len));
    return true;
}

bool DsClient::readServerHello(const Bytes& data)
{
    pending_.insert(pending_.end(), data.begin(), data.end());
    Record r;
    while (!helloDone_ && nextRecord(r)) {
        if (r.type == 21) {
            error = "server sent alert " + std::to_string(r.body.size() > 1 ? r.body[1] : -1);
            return false;
        }
        if (r.type != 22) {
            error = "unexpected record type " + std::to_string(r.type);
            return false;
        }
        hsBuf_.insert(hsBuf_.end(), r.body.begin(), r.body.end());
        Bytes msg;
        while (takeHandshake(msg)) {
            transcript_.insert(transcript_.end(), msg.begin(), msg.end());
            if (msg[0] == 2) {  // ServerHello
                if (msg.size() < 4 + 2 + 32 + 1) {
                    error = "short ServerHello";
                    return false;
                }
                serverVersion = static_cast<std::uint16_t>(msg[4] << 8 | msg[5]);
                serverRandom_.assign(msg.begin() + 6, msg.begin() + 38);
                const std::size_t sid = msg[38];
                if (msg.size() < 39 + sid + 3) {
                    error = "short ServerHello";
                    return false;
                }
                suite = static_cast<std::uint16_t>(msg[39 + sid] << 8 | msg[40 + sid]);
            } else if (msg[0] == 11) {  // Certificate
                std::size_t off = 7;   // header 4 + list length 3
                while (off + 3 <= msg.size()) {
                    const std::size_t l = static_cast<std::size_t>(msg[off] << 16 | msg[off + 1] << 8 | msg[off + 2]);
                    off += 3;
                    if (off + l > msg.size())
                        break;
                    chain.emplace_back(msg.begin() + static_cast<std::ptrdiff_t>(off),
                                       msg.begin() + static_cast<std::ptrdiff_t>(off + l));
                    off += l;
                }
                if (!chain.empty())
                    serverCertDer_ = chain.front();
            } else if (msg[0] == 14) {  // ServerHelloDone
                helloDone_ = true;
            } else {
                error = "unexpected handshake message " + std::to_string(msg[0]);
                return false;
            }
        }
    }
    if (!error.empty())
        return false;
    if (helloDone_ && (serverVersion != 0x0300 || (suite != 4 && suite != 5) || serverCertDer_.empty())) {
        error = "bad server hello: version " + std::to_string(serverVersion) + " suite " + std::to_string(suite);
        return false;
    }
    return helloDone_;
}

Bytes DsClient::mac(bool client, std::uint64_t seq, std::uint8_t type, const Bytes& content) const
{
    const Bytes& secret = client ? clientMac_ : serverMac_;
    const bool isMd5 = suite == 4;
    const std::size_t padLen = isMd5 ? 48 : 40;
    Bytes seqType(11);
    for (int i = 0; i < 8; ++i)
        seqType[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(seq >> (56 - 8 * i));
    seqType[8] = type;
    seqType[9] = static_cast<std::uint8_t>(content.size() >> 8);
    seqType[10] = static_cast<std::uint8_t>(content.size());
    const Bytes inner = cat({secret, Bytes(padLen, 0x36), seqType, content});
    const Bytes ih = isMd5 ? md5(inner) : sha1(inner);
    const Bytes outer = cat({secret, Bytes(padLen, 0x5C), ih});
    return isMd5 ? md5(outer) : sha1(outer);
}

Bytes DsClient::finished(bool client) const
{
    const Bytes sender = client ? Bytes{0x43, 0x4C, 0x4E, 0x54} : Bytes{0x53, 0x52, 0x56, 0x52};
    const Bytes m = md5(cat({master_, Bytes(48, 0x5C), md5(cat({transcript_, sender, master_, Bytes(48, 0x36)}))}));
    const Bytes s = sha1(cat({master_, Bytes(40, 0x5C), sha1(cat({transcript_, sender, master_, Bytes(40, 0x36)}))}));
    return cat({m, s});
}

Bytes DsClient::clientFlight()
{
    // Pre-master secret: client version (3.0) + 46 random bytes, RSA PKCS#1 v1.5 to the server certificate.
    Bytes pms(48);
    osRandom(nullptr, pms.data(), pms.size());
    pms[0] = 3;
    pms[1] = 0;
    mbedtls_x509_crt crt;
    mbedtls_x509_crt_init(&crt);
    Bytes encrypted(256);
    std::size_t olen = 0;
    if (mbedtls_x509_crt_parse_der(&crt, serverCertDer_.data(), serverCertDer_.size()) != 0
        || mbedtls_pk_encrypt(&crt.pk, pms.data(), pms.size(), encrypted.data(), &olen, encrypted.size(), osRandom,
                              nullptr)
               != 0) {
        error = "cannot encrypt the pre-master secret";
        mbedtls_x509_crt_free(&crt);
        return {};
    }
    mbedtls_x509_crt_free(&crt);
    encrypted.resize(olen);

    // SSL 3.0: the encrypted secret has no length prefix (TLS added one).
    const Bytes cke = cat({Bytes{0x10, 0x00, static_cast<std::uint8_t>(olen >> 8), static_cast<std::uint8_t>(olen)}, encrypted});
    transcript_.insert(transcript_.end(), cke.begin(), cke.end());

    master_ = ssl3Prf(pms, cat({clientRandom_, serverRandom_}), 48);
    const std::size_t h = suite == 4 ? 16 : 20;
    const Bytes kb = ssl3Prf(master_, cat({serverRandom_, clientRandom_}), 2 * h + 32);
    clientMac_.assign(kb.begin(), kb.begin() + static_cast<std::ptrdiff_t>(h));
    serverMac_.assign(kb.begin() + static_cast<std::ptrdiff_t>(h), kb.begin() + static_cast<std::ptrdiff_t>(2 * h));
    clientRc4_ = std::make_unique<mbedtls_arc4_context>();
    serverRc4_ = std::make_unique<mbedtls_arc4_context>();
    mbedtls_arc4_init(clientRc4_.get());
    mbedtls_arc4_init(serverRc4_.get());
    mbedtls_arc4_setup(clientRc4_.get(), kb.data() + 2 * h, 16);
    mbedtls_arc4_setup(serverRc4_.get(), kb.data() + 2 * h + 16, 16);

    const Bytes fin = cat({Bytes{0x14, 0x00, 0x00, 0x24}, finished(true)});
    transcript_.insert(transcript_.end(), fin.begin(), fin.end());

    return cat({record(22, cke), record(20, Bytes{0x01}), seal(22, fin)});
}

Bytes DsClient::seal(std::uint8_t type, const Bytes& content)
{
    Bytes plain = cat({content, mac(true, clientSeq_++, type, content)});
    Bytes ct(plain.size());
    mbedtls_arc4_crypt(clientRc4_.get(), plain.size(), plain.data(), ct.data());
    return record(type, ct);
}

Bytes DsClient::encrypt(const Bytes& appData)
{
    Bytes out;
    std::size_t off = 0;
    do {
        const std::size_t n = std::min<std::size_t>(appData.size() - off, 16384);
        const Bytes content(appData.begin() + static_cast<std::ptrdiff_t>(off), appData.begin() + static_cast<std::ptrdiff_t>(off + n));
        out = cat({out, seal(23, content)});
        off += n;
    } while (off < appData.size());
    return out;
}

bool DsClient::readServerFinished(const Bytes& data)
{
    pending_.insert(pending_.end(), data.begin(), data.end());
    Record r;
    while (nextRecord(r)) {
        if (!error.empty())
            return false;
        if (r.type == 20 && !serverEncrypting_) {
            serverEncrypting_ = true;
            continue;
        }
        if (r.type == 22 && serverEncrypting_) {
            const Bytes expect = cat({Bytes{0x14, 0x00, 0x00, 0x24}, finished(false)});
            if (r.body != expect) {
                error = "server Finished does not verify";
                return false;
            }
            return true;
        }
        error = "unexpected record " + std::to_string(r.type) + " while waiting for Finished";
        return false;
    }
    return false;
}

bool DsClient::read(const Bytes& data, Bytes& plain)
{
    pending_.insert(pending_.end(), data.begin(), data.end());
    Record r;
    while (nextRecord(r)) {
        if (!error.empty())
            return false;
        if (r.type == 23) {
            plain.insert(plain.end(), r.body.begin(), r.body.end());
        } else if (r.type == 21 && r.body.size() == 2 && r.body[1] == 0) {
            sawCloseNotify = true;
        } else {
            error = "unexpected record " + std::to_string(r.type);
            return false;
        }
    }
    return true;
}

}  // namespace ds
