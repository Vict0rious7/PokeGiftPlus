/*
 * This file is part of PokeGiftPlus.
 * What every page shares: the library, the certificates, the server, the settings, and display names.
 */

#ifndef FORM_APPCONTEXT_HPP
#define FORM_APPCONTEXT_HPP

#include <Core/Event/Library.hpp>
#include <Core/Net/Certificates.hpp>
#include <Core/Net/Server.hpp>
#include <QObject>

class AppContext : public QObject
{
    Q_OBJECT
public:
    explicit AppContext(const QString &dataDir, QObject *parent = nullptr);

    Event::Library library;
    Net::Certificates certificates;
    Net::Profiles profiles;
    Net::Server *server;
    QString loadError;

    // Settings (state.json "settings")
    QString theme() const; // auto | dark | light
    QString interfaceIp() const; // empty = automatic
    bool startOnLaunch() const;
    void setSetting(const QString &key, const QJsonValue &value);
    // The IP the server uses: the chosen one, else the default-route one.
    QString serverIp() const;
    bool ipIsAutomatic() const;
    Net::Ports ports() const;
    void setPorts(const Net::Ports &ports)
    {
        ports_ = ports;
    }

    // Starts / stops the server with the current settings.
    void startServer();
    void stopServer();

    // "Platinum (French)" for CPUF; "Unknown game (ABCD)" for codes this app doesn't know.
    static QString codeName(const QString &code);
    static QString languageName(QChar letter);
    static QString contentText(const Event::Parsed &parsed);
    static QString gamesText(const Event::Parsed &parsed);

signals:
    // Something the steps depend on changed (certificate, library, choices, server, sessions).
    void changed();

private:
    Net::Ports ports_;
};

#endif
