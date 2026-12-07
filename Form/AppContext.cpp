/*
 * This file is part of PokeGiftPlus.
 */

#include "AppContext.hpp"
#include <Core/Event/GameCodes.hpp>
#include <Core/Event/Species.hpp>
#include <Core/Net/Interfaces.hpp>

AppContext::AppContext(const QString &dataDir, QObject *parent) :
    QObject(parent), library(dataDir), certificates(dataDir), profiles(dataDir), server(nullptr)
{
    library.load(&loadError);
    certificates.load();
    profiles.load();
    server = new Net::Server(&library, &certificates, &profiles, this);
    connect(server, &Net::Server::statesChanged, this, &AppContext::changed);
    connect(server->sessions(), &Net::SessionTracker::sessionChanged, this, &AppContext::changed);
}

QString AppContext::theme() const
{
    return library.settings().value("theme").toString(QStringLiteral("auto"));
}

QString AppContext::interfaceIp() const
{
    return library.settings().value("interface_ip").toString();
}

bool AppContext::startOnLaunch() const
{
    return library.settings().value("start_on_launch").toBool(true);
}

void AppContext::setSetting(const QString &key, const QJsonValue &value)
{
    QJsonObject s = library.settings();
    s[key] = value;
    library.setSettings(s);
}

bool AppContext::ipIsAutomatic() const
{
    const QString chosen = interfaceIp();
    if (chosen.isEmpty())
    {
        return true;
    }
    for (const auto &i : Net::interfaces())
    {
        if (i.ip == chosen)
        {
            return false;
        }
    }
    return true; // the chosen address is gone: back to automatic
}

QString AppContext::serverIp() const
{
    return ipIsAutomatic() ? Net::defaultIp() : interfaceIp();
}

Net::Ports AppContext::ports() const
{
    return ports_;
}

void AppContext::startServer()
{
    server->start(serverIp(), ports_);
    emit changed();
}

void AppContext::stopServer()
{
    server->stop();
    emit changed();
}

QString AppContext::languageName(QChar letter)
{
    switch (letter.toUpper().toLatin1())
    {
    case 'J':
        return tr("Japanese");
    case 'E':
        return tr("English, Americas");
    case 'P':
        return tr("English, Europe");
    case 'O':
        return tr("English");
    case 'F':
        return tr("French");
    case 'D':
        return tr("German");
    case 'I':
        return tr("Italian");
    case 'S':
        return tr("Spanish");
    case 'K':
        return tr("Korean");
    default:
        return QString(letter);
    }
}

QString AppContext::codeName(const QString &code)
{
    auto g = Event::parseCode(code.toStdString());
    if (!g)
    {
        return code.isEmpty() ? tr("Unknown game") : tr("Unknown game (%1)").arg(code);
    }
    return QStringLiteral("%1 (%2)").arg(QString::fromStdString(g->game), languageName(code.at(3)));
}

QString AppContext::contentText(const Event::Parsed &p)
{
    if (p.content.kind == "pokemon")
    {
        if (p.content.species)
        {
            const QString name = QString::fromStdString(Event::speciesName(*p.content.species));
            const QString what = p.content.label == "Pokémon" ? tr("Pokémon") : QString::fromStdString(p.content.label);
            return tr("%1: %2 (#%3)").arg(what, name).arg(*p.content.species);
        }
        return QString::fromStdString(p.content.label);
    }
    if (p.content.kind == "item" && p.content.item)
    {
        return tr("Item #%1").arg(*p.content.item);
    }
    return QString::fromStdString(p.content.label);
}

QString AppContext::gamesText(const Event::Parsed &p)
{
    QStringList names;
    for (const auto &g : p.games)
    {
        names << QString::fromStdString(g);
    }
    QString text = names.join(QStringLiteral(", "));
    if (p.langs)
    {
        QStringList langs;
        for (const auto &l : *p.langs)
        {
            langs << QString::fromStdString(l).toUpper();
        }
        text += tr(" — %1 only").arg(langs.join('/'));
    }
    return text;
}
