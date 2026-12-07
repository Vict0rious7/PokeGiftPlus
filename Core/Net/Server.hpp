/*
 * This file is part of PokeGiftPlus.
 * Everything the DS talks to, in one object: DNS, HTTP (80), HTTPS (443), the DS-facing handler, sessions.
 * Used by the window and by headless mode.
 */

#ifndef NET_SERVER_HPP
#define NET_SERVER_HPP

#include <Core/Event/Library.hpp>
#include <Core/Net/BindError.hpp>
#include <Core/Net/Certificates.hpp>
#include <Core/Net/Profiles.hpp>
#include <Core/Net/Session.hpp>
#include <QHash>
#include <QHostAddress>
#include <QObject>

class QTimer;

namespace Net
{
    class DnsServer;
    class GameSpyServer;
    class HttpServer;

    struct Ports
    {
        quint16 dns = 53;
        quint16 http = 80;
        quint16 https = 443;
        quint16 gsAvailable = 27900; // GameSpy availability check (UDP), Gen 5
        quint16 gpcm = 29900; // GameSpy presence login (TCP), Gen 5
    };

    class Server : public QObject
    {
        Q_OBJECT
    public:
        Server(Event::Library *library, Certificates *certificates, Profiles *profiles, QObject *parent = nullptr);
        ~Server() override;

        // Starts the services (DNS, HTTP, HTTPS, GameSpy check, GameSpy login) on that IP; each gets its own state.
        // Returns true if all of them run.
        bool start(const QString &ip, const Ports &ports = {});
        void stop();
        bool isRunning() const
        {
            return running_;
        }
        QString ip() const
        {
            return ip_;
        }
        QList<ServiceState> states() const
        {
            return states_;
        }

        SessionTracker *sessions()
        {
            return &tracker_;
        }

        // The full wire response for one HTTP request (also used by tests); records the session step.
        QByteArray respond(const QString &method, const QString &path, const QByteArray &body, const QString &peerIp, bool secure);

    signals:
        void statesChanged();
        void stepRecorded(int sessionId, const Net::SessionStep &step, const QString &peerIp);

    private:
        Event::Library *library_;
        Certificates *certificates_;
        Profiles *profiles_;
        SessionTracker tracker_;
        QHash<QString, GameSpy::NasLogin> logins_; // NAS login token -> what GPCM needs
        QStringList loginOrder_;
        DnsServer *dns_;
        HttpServer *http_;
        HttpServer *https_;
        GameSpyServer *gamespy_;
        QTimer *ticker_;
        QList<ServiceState> states_;
        QString ip_;
        bool running_ = false;
    };
}

#endif
