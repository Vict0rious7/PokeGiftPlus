/*
 * This file is part of PokeGiftPlus.
 * STUB of Core/Tls/Tls.hpp (the API in docs/DESIGN.md, "Core/Tls API"). Used only while Core/Tls is not in the
 * tree: it compiles and links, but imports fail and every TLS connection fails with a plain reason.
 */

#ifndef POKEGIFTPLUS_TLS_HPP
#define POKEGIFTPLUS_TLS_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Tls
{
    using Bytes = std::vector<std::uint8_t>;

    struct WiiCert
    {
        std::string certPem;
        std::string keyPem;
        std::string subject;
        std::string notAfter;
    };
    std::optional<WiiCert> importPkcs12(const Bytes &p12, const std::string &password, std::string &error);
    std::optional<WiiCert> importPem(const std::string &certPem, const std::string &keyPem, std::string &error);

    struct ServerCreds
    {
        std::string chainPem;
        std::string keyPem;
    };
    std::optional<ServerCreds> makeServerCreds(const WiiCert &wii, std::string &error);

    class ServerContext
    {
    public:
        static std::unique_ptr<ServerContext> create(const ServerCreds &creds, std::string &error);
    };

    class ServerSession
    {
    public:
        explicit ServerSession(const ServerContext &ctx);
        bool feed(const std::uint8_t *data, std::size_t size);
        Bytes takeOutgoing();
        Bytes takePlaintext();
        bool send(const std::uint8_t *data, std::size_t size);
        void close();
        bool handshakeDone() const;
        bool failed() const;
        std::string error() const;
        std::string cipherName() const;

    private:
        bool failed_ = false;
    };
}

#endif
