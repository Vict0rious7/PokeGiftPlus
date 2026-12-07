// Randomness, threading, error text, PEM and DER helpers.
#include "TlsInternal.hpp"

#include <mbedtls/base64.h>
#include <mbedtls/error.h>
#include <mbedtls/threading.h>

#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <bcrypt.h>
#  if defined(_MSC_VER)
#    pragma comment(lib, "bcrypt.lib")
#  endif
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#  include <stdlib.h>   // arc4random_buf
#elif defined(__linux__)
#  include <cerrno>
#  include <fcntl.h>
#  include <sys/random.h>
#  include <unistd.h>
#endif

namespace Tls::detail {

// ---- Randomness ------------------------------------------------------------------------------------

int osRandom(void*, unsigned char* out, std::size_t len)
{
#if defined(_WIN32)
    while (len > 0) {
        const ULONG chunk = len > 0x10000000 ? 0x10000000 : static_cast<ULONG>(len);
        if (BCryptGenRandom(nullptr, out, chunk, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
            return -1;
        out += chunk;
        len -= chunk;
    }
    return 0;
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    arc4random_buf(out, len);
    return 0;
#elif defined(__linux__)
    while (len > 0) {
        const ssize_t n = getrandom(out, len, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            // Kernels older than 3.17: fall back to /dev/urandom.
            const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
            if (fd < 0)
                return -1;
            while (len > 0) {
                const ssize_t r = ::read(fd, out, len);
                if (r <= 0) {
                    if (r < 0 && errno == EINTR)
                        continue;
                    ::close(fd);
                    return -1;
                }
                out += r;
                len -= static_cast<std::size_t>(r);
            }
            ::close(fd);
            return 0;
        }
        out += n;
        len -= static_cast<std::size_t>(n);
    }
    return 0;
#else
#  error "No OS random source for this platform"
#endif
}

// ---- Threading -------------------------------------------------------------------------------------

namespace {

void mutexInit(mbedtls_threading_mutex_t* m)
{
    if (!m)
        return;
    m->mutex = new (std::nothrow) std::mutex;
    m->is_valid = m->mutex != nullptr;
}

void mutexFree(mbedtls_threading_mutex_t* m)
{
    if (!m || !m->is_valid)
        return;
    delete static_cast<std::mutex*>(m->mutex);
    m->mutex = nullptr;
    m->is_valid = 0;
}

int mutexLock(mbedtls_threading_mutex_t* m)
{
    if (!m || !m->is_valid)
        return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
    static_cast<std::mutex*>(m->mutex)->lock();
    return 0;
}

int mutexUnlock(mbedtls_threading_mutex_t* m)
{
    if (!m || !m->is_valid)
        return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
    static_cast<std::mutex*>(m->mutex)->unlock();
    return 0;
}

}  // namespace

void ensureThreading()
{
    static std::once_flag once;
    std::call_once(once, [] { mbedtls_threading_set_alt(mutexInit, mutexFree, mutexLock, mutexUnlock); });
}

namespace {
// Also at load time: an RSA context initialised before the mutex functions exist would never lock.
const bool kThreadingInstalled = (ensureThreading(), true);
}  // namespace

std::string mbedtlsText(int ret)
{
    char buf[200] = {};
    mbedtls_strerror(ret, buf, sizeof buf);
    char head[32];
    std::snprintf(head, sizeof head, "%s0x%04X ", ret < 0 ? "-" : "", static_cast<unsigned>(ret < 0 ? -ret : ret));
    return head + std::string(buf);
}

// ---- Encoding --------------------------------------------------------------------------------------

std::string derToPem(const Bytes& der, std::string_view label)
{
    if (der.empty())
        return {};
    std::size_t olen = 0;
    mbedtls_base64_encode(nullptr, 0, &olen, der.data(), der.size());
    std::string b64(olen, '\0');
    if (mbedtls_base64_encode(reinterpret_cast<unsigned char*>(b64.data()), b64.size(), &olen, der.data(),
                              der.size()) != 0)
        return {};
    b64.resize(olen);
    std::string out = "-----BEGIN " + std::string(label) + "-----\n";
    for (std::size_t i = 0; i < b64.size(); i += 64)
        out += b64.substr(i, 64) + "\n";
    out += "-----END " + std::string(label) + "-----\n";
    return out;
}

std::string toHex(const std::uint8_t* data, std::size_t size)
{
    static const char* digits = "0123456789abcdef";
    std::string s;
    s.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        s += digits[data[i] >> 4];
        s += digits[data[i] & 15];
    }
    return s;
}

Bytes fromHex(std::string_view hex)
{
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    Bytes out;
    int hi = -1;
    for (char c : hex) {
        const int v = nib(c);
        if (v < 0)
            continue;
        if (hi < 0) {
            hi = v;
        } else {
            out.push_back(static_cast<std::uint8_t>(hi << 4 | v));
            hi = -1;
        }
    }
    return out;
}

// ---- DER reader ------------------------------------------------------------------------------------

bool Der::header(int& tag, std::size_t& len)
{
    if (end_ - p_ < 2)
        return false;
    tag = *p_++;
    if ((tag & 0x1F) == 0x1F)
        return false;  // high tag numbers never occur in what we read
    std::size_t l = *p_++;
    if (l & 0x80) {
        const std::size_t n = l & 0x7F;
        if (n == 0 || n > sizeof(std::size_t) || static_cast<std::size_t>(end_ - p_) < n)
            return false;  // n == 0: BER indefinite length
        l = 0;
        for (std::size_t i = 0; i < n; ++i)
            l = (l << 8) | *p_++;
    }
    if (l > static_cast<std::size_t>(end_ - p_))
        return false;
    len = l;
    return true;
}

bool Der::element(int tag, Der* inner, Bytes* raw)
{
    const std::uint8_t* start = p_;
    int t = 0;
    std::size_t len = 0;
    if (!header(t, len) || t != tag) {
        p_ = start;
        return false;
    }
    if (inner)
        *inner = Der(p_, len);
    p_ += len;
    if (raw)
        raw->assign(start, p_);
    return true;
}

bool Der::skip()
{
    int t = 0;
    std::size_t len = 0;
    const std::uint8_t* start = p_;
    if (!header(t, len)) {
        p_ = start;
        return false;
    }
    p_ += len;
    return true;
}

bool Der::oid(Bytes& out)
{
    Der inner;
    if (!element(0x06, &inner))
        return false;
    out.assign(inner.p_, inner.end_);
    return !out.empty();
}

bool Der::integerBytes(Bytes& out)
{
    Der inner;
    if (!element(0x02, &inner) || inner.atEnd())
        return false;
    out.assign(inner.p_, inner.end_);
    return true;
}

bool Der::integer(long& out)
{
    Bytes b;
    if (!integerBytes(b) || b.size() > 4 || (b[0] & 0x80))
        return false;
    long v = 0;
    for (auto c : b)
        v = (v << 8) | c;
    out = v;
    return true;
}

bool Der::constructedOctets(Der inner, Bytes& out, int depth)
{
    if (depth > 8)
        return false;
    while (!inner.atEnd()) {
        if (inner.peekTag() == 0x04) {
            Der prim;
            if (!inner.element(0x04, &prim))
                return false;
            out.insert(out.end(), prim.p_, prim.end_);
        } else if (inner.peekTag() == 0x24) {
            Der cons;
            if (!inner.element(0x24, &cons) || !constructedOctets(cons, out, depth + 1))
                return false;
        } else {
            return false;
        }
    }
    return true;
}

bool Der::octetString(Bytes& out)
{
    Der inner;
    out.clear();
    if (element(0x04, &inner)) {
        out.assign(inner.p_, inner.end_);
        return true;
    }
    if (element(0x24, &inner))
        return constructedOctets(inner, out, 0);
    return false;
}

bool Der::implicitOctetString(int n, Bytes& out)
{
    Der inner;
    out.clear();
    if (element(0x80 | n, &inner)) {
        out.assign(inner.p_, inner.end_);
        return true;
    }
    if (element(0xA0 | n, &inner))
        return constructedOctets(inner, out, 0);
    return false;
}

// ---- DER writer ------------------------------------------------------------------------------------

Bytes tlv(int tag, const Bytes& contents)
{
    Bytes out;
    out.push_back(static_cast<std::uint8_t>(tag));
    const std::size_t n = contents.size();
    if (n < 0x80) {
        out.push_back(static_cast<std::uint8_t>(n));
    } else {
        Bytes len;
        for (std::size_t v = n; v; v >>= 8)
            len.insert(len.begin(), static_cast<std::uint8_t>(v & 0xFF));
        out.push_back(static_cast<std::uint8_t>(0x80 | len.size()));
        out.insert(out.end(), len.begin(), len.end());
    }
    out.insert(out.end(), contents.begin(), contents.end());
    return out;
}

Bytes cat(std::initializer_list<Bytes> parts)
{
    Bytes out;
    for (const auto& p : parts)
        out.insert(out.end(), p.begin(), p.end());
    return out;
}

Bytes derOid(std::initializer_list<std::uint8_t> encoded)
{
    return tlv(0x06, Bytes(encoded));
}

Bytes derInteger(const Bytes& bigEndianUnsigned)
{
    std::size_t i = 0;
    while (i + 1 < bigEndianUnsigned.size() && bigEndianUnsigned[i] == 0)
        ++i;
    Bytes v;
    v.reserve(bigEndianUnsigned.size() - i + 1);
    if (i >= bigEndianUnsigned.size()) {
        v.push_back(0);
    } else {
        if (bigEndianUnsigned[i] & 0x80)
            v.push_back(0);  // keep it positive
        v.insert(v.end(), bigEndianUnsigned.begin() + static_cast<std::ptrdiff_t>(i), bigEndianUnsigned.end());
    }
    return tlv(0x02, v);
}

Bytes derInteger(long v)
{
    Bytes b(sizeof(unsigned long));
    unsigned long u = static_cast<unsigned long>(v);
    for (std::size_t k = b.size(); k-- > 0; u >>= 8)
        b[k] = static_cast<std::uint8_t>(u & 0xFF);
    return derInteger(b);
}

}  // namespace Tls::detail
