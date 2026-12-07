// Minimal test harness for Core/Tls (plain C++, no Qt, no third-party framework).
#pragma once

#include "TlsInternal.hpp"

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace th {

struct Case {
    const char* name;
    void (*fn)();
};
std::vector<Case>& registry();
struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};
void reportFailure(const char* file, int line, const std::string& what);

inline Tls::Bytes bytes(const std::string& s) { return Tls::Bytes(s.begin(), s.end()); }
inline std::string str(const Tls::Bytes& b) { return std::string(b.begin(), b.end()); }

}  // namespace th

#define TEST(name)                                          \
    static void name();                                     \
    static th::Registrar registrar_##name(#name, name);     \
    static void name()

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            th::reportFailure(__FILE__, __LINE__, "CHECK(" #cond ")");  \
            return;                                                     \
        }                                                               \
    } while (0)

#define CHECK_MSG(cond, msg)                                                                     \
    do {                                                                                         \
        if (!(cond)) {                                                                           \
            th::reportFailure(__FILE__, __LINE__, std::string("CHECK(" #cond "): ") + (msg));    \
            return;                                                                              \
        }                                                                                        \
    } while (0)

#define CHECK_EQ_HEX(actual, expectedHex)                                                                   \
    do {                                                                                                    \
        const std::string a_ = Tls::detail::toHex(actual);                                                  \
        const std::string e_ = (expectedHex);                                                               \
        if (a_ != e_) {                                                                                     \
            th::reportFailure(__FILE__, __LINE__, "expected " + e_ + "\n        got      " + a_);          \
            return;                                                                                         \
        }                                                                                                   \
    } while (0)
