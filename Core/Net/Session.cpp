/*
 * This file is part of PokeGiftPlus.
 */

#include "Session.hpp"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace Net
{
    const QStringList &stepOrder()
    {
        static const QStringList order = { "dns", "conntest", "login", "svcloc", "count", "list", "download" };
        return order;
    }

    const QStringList &stepOrderGen5()
    {
        static const QStringList order = { "dns", "conntest", "gs-avail", "login", "gs-login", "svcloc", "list", "download" };
        return order;
    }

    bool Session::isGen5() const
    {
        if (gamecd.startsWith(QLatin1String("IR")))
            return true;
        for (const auto &s : steps)
            if (s.name.startsWith(QLatin1String("gs-")))
                return true;
        return false;
    }

    const QStringList &Session::order() const
    {
        return isGen5() ? stepOrderGen5() : stepOrder();
    }

    QJsonObject SessionStep::toJson() const
    {
        QJsonObject o { { "name", name }, { "ok", ok }, { "detail", detail }, { "time", time.toString(Qt::ISODateWithMs) } };
        if (!gamecd.isEmpty())
            o["gamecd"] = gamecd;
        if (count >= 0)
            o["count"] = count;
        if (!eventTitle.isEmpty())
            o["event"] = eventTitle;
        return o;
    }

    const SessionStep *Session::lastStep(const QString &name) const
    {
        for (auto it = steps.rbegin(); it != steps.rend(); ++it)
        {
            if (it->name == name)
            {
                return &*it;
            }
        }
        return nullptr;
    }

    Session::Result Session::result() const
    {
        if (const auto *d = lastStep("download"); d && d->ok)
        {
            return Result::Delivered;
        }
        // The last count or list of a known game said there is nothing to offer.
        for (auto it = steps.rbegin(); it != steps.rend(); ++it)
        {
            if (it->name == "count" || it->name == "list")
            {
                if (it->count == 0)
                    return Result::NoGift;
                break;
            }
        }
        for (const auto &s : steps)
        {
            if (!s.ok && s.name != "unknown")
            {
                return Result::Failed;
            }
        }
        if (closed && onlyConnectionTest())
        {
            return Result::ConnectionTest;
        }
        return closed ? Result::Stalled : Result::InProgress;
    }

    bool Session::onlyConnectionTest() const
    {
        bool lookup = false, conntest = false;
        for (const auto &s : steps)
        {
            if (!s.ok || !s.gamecd.isEmpty())
                return false;
            if (s.name == "conntest")
                conntest = true;
            else if (s.name == "dns" && s.detail.startsWith(QLatin1String("conntest.")))
                lookup = true;
            else
                return false;
        }
        return lookup && conntest;
    }

    QString Session::resultKey(Result r)
    {
        switch (r)
        {
        case Result::InProgress:
            return "in-progress";
        case Result::Delivered:
            return "delivered";
        case Result::NoGift:
            return "no-gift";
        case Result::Failed:
            return "failed";
        case Result::Stalled:
            return "stalled";
        case Result::ConnectionTest:
            return "connection-test";
        }
        return {};
    }

    QString Session::summary() const
    {
        QStringList parts;
        for (const QString &name : order())
        {
            if (const auto *s = lastStep(name))
            {
                parts << name + (s->ok ? QStringLiteral(" ✓") : QStringLiteral(" ✗"));
            }
        }
        return parts.join(QStringLiteral(" · "));
    }

    QJsonObject Session::toJson() const
    {
        QJsonArray list;
        for (const auto &s : steps)
        {
            list.append(s.toJson());
        }
        return QJsonObject { { "id", id },
                             { "ip", ip },
                             { "gamecd", gamecd },
                             { "start", start.toString(Qt::ISODateWithMs) },
                             { "end", last.toString(Qt::ISODateWithMs) },
                             { "result", resultKey(result()) },
                             { "summary", summary() },
                             { "steps", list } };
    }

    SessionTracker::SessionTracker(QObject *parent) : QObject(parent)
    {
    }

    const Session *SessionTracker::session(int id) const
    {
        for (const auto &s : sessions_)
        {
            if (s.id == id)
            {
                return &s;
            }
        }
        return nullptr;
    }

    const Session *SessionTracker::openSession(const QString &ip) const
    {
        for (auto it = sessions_.rbegin(); it != sessions_.rend(); ++it)
            if (it->ip == ip && !it->closed)
                return &*it;
        return nullptr;
    }

    const Session &SessionTracker::record(const QString &ip, SessionStep step)
    {
        if (!step.time.isValid())
        {
            step.time = QDateTime::currentDateTimeUtc();
        }
        Session *current = nullptr;
        for (auto it = sessions_.rbegin(); it != sessions_.rend(); ++it)
        {
            if (it->ip == ip && !it->closed)
            {
                if (it->last.secsTo(step.time) >= silence_)
                {
                    close(*it);
                }
                else
                {
                    current = &*it;
                }
                break;
            }
        }
        if (!current)
        {
            Session s;
            s.id = nextId_++;
            s.ip = ip;
            s.start = step.time;
            sessions_.append(s);
            current = &sessions_.last();
            // Keep memory bounded: closed sessions beyond 200 are only in sessions.jsonl.
            while (sessions_.size() > 200 && sessions_.first().closed)
            {
                sessions_.removeFirst();
                current = &sessions_.last();
            }
        }
        // DNS: one step per name per session (the DS asks again and again).
        if (step.name == "dns")
        {
            for (const auto &s : current->steps)
            {
                if (s.name == "dns" && s.detail == step.detail)
                {
                    current->last = step.time;
                    return *current;
                }
            }
        }
        current->last = step.time;
        if (!step.gamecd.isEmpty())
        {
            current->gamecd = step.gamecd;
            seen_[step.gamecd] = step.time;
        }
        current->steps.append(step);
        const int id = current->id;
        emit stepRecorded(id, step);
        emit sessionChanged(id);
        return *session(id);
    }

    void SessionTracker::close(Session &s)
    {
        if (s.closed)
        {
            return;
        }
        s.closed = true;
        if (!logPath_.isEmpty())
        {
            QFile f(logPath_);
            if (f.open(QIODevice::Append))
            {
                f.write(QJsonDocument(s.toJson()).toJson(QJsonDocument::Compact) + '\n');
            }
        }
        emit sessionChanged(s.id);
    }

    void SessionTracker::tick(const QDateTime &now)
    {
        for (auto &s : sessions_)
        {
            if (!s.closed && s.last.secsTo(now) >= silence_)
            {
                close(s);
            }
        }
    }

    void SessionTracker::closeAll()
    {
        for (auto &s : sessions_)
        {
            close(s);
        }
    }
}
