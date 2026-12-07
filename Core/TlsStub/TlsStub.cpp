/*
 * This file is part of PokeGiftPlus.
 * STUB of Core/Tls: see include/Core/Tls/Tls.hpp.
 */

#include <Core/Tls/Tls.hpp>

namespace Tls
{
    namespace
    {
        const char *const notBuilt = "this build has no TLS support (Core/Tls is missing), so certificates can't be used";
    }

    std::optional<WiiCert> importPkcs12(const Bytes &, const std::string &, std::string &error)
    {
        error = notBuilt;
        return std::nullopt;
    }

    std::optional<WiiCert> importPem(const std::string &, const std::string &, std::string &error)
    {
        error = notBuilt;
        return std::nullopt;
    }

    std::optional<ServerCreds> makeServerCreds(const WiiCert &, std::string &error)
    {
        error = notBuilt;
        return std::nullopt;
    }

    std::unique_ptr<ServerContext> ServerContext::create(const ServerCreds &, std::string &error)
    {
        error = notBuilt;
        return nullptr;
    }

    ServerSession::ServerSession(const ServerContext &)
    {
    }

    bool ServerSession::feed(const std::uint8_t *, std::size_t)
    {
        failed_ = true;
        return false;
    }

    Bytes ServerSession::takeOutgoing()
    {
        return {};
    }

    Bytes ServerSession::takePlaintext()
    {
        return {};
    }

    bool ServerSession::send(const std::uint8_t *, std::size_t)
    {
        return false;
    }

    void ServerSession::close()
    {
    }

    bool ServerSession::handshakeDone() const
    {
        return false;
    }

    bool ServerSession::failed() const
    {
        return failed_;
    }

    std::string ServerSession::error() const
    {
        return notBuilt;
    }

    std::string ServerSession::cipherName() const
    {
        return {};
    }
}
