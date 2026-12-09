/*
 * This file is part of PokeGiftPlus.
 * DS sessions: every DS-facing request (DNS included) records a step; steps from one DS IP form a session, and a
 * new session starts after 60 s of silence. Closed sessions are appended to sessions.jsonl (one JSON line each).
 */

#ifndef NET_SESSION_HPP
#define NET_SESSION_HPP

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

namespace Net
{
    struct SessionStep
    {
        QString name; // dns | conntest | login | svcloc | profile | count | list | download | unknown
        bool ok = false;
        QString detail;
        QString gamecd;
        QDateTime time;
        int count = -1; // count / list steps of a known game: gifts offered (0 or 1)
        QString eventTitle;
        QJsonObject toJson() const;
    };

    struct Session
    {
        enum class Result
        {
            InProgress,
            Delivered, // "Gift sent"
            NoGift, // count 0
            Failed,
            Stalled, // closed before the end: "Stopped responding"
            ConnectionTest // only DNS + conntest, then nothing: the DS's own connection test (WFC settings), a pass
        };

        int id = 0;
        QString ip;
        QDateTime start;
        QDateTime last;
        QString gamecd; // last code seen
        bool closed = false;
        QList<SessionStep> steps;

        Result result() const;
        // Gen 5 sessions go through GameSpy and skip count (by game code, or GameSpy steps seen).
        bool isGen5() const;
        // The steps this session's game goes through, in order.
        const QStringList &order() const;
        // Last occurrence of a step, or nullptr.
        const SessionStep *lastStep(const QString &name) const;
        // "dns ✓ · conntest ✓ · login ✗" in the canonical order, one entry per step seen.
        QString summary() const;
        QJsonObject toJson() const;
        // Only the DNS lookup and GET of conntest, all ok: what the WFC settings' connection test does (a game asks for
        // nas.nintendowifi.net next).
        bool onlyConnectionTest() const;
        static QString resultKey(Result r); // in-progress, delivered, no-gift, failed, stalled, connection-test
    };

    // Step order for timelines and summaries: Gen 4, and Gen 5 (GameSpy check and login, no count).
    const QStringList &stepOrder();
    const QStringList &stepOrderGen5();

    class SessionTracker : public QObject
    {
        Q_OBJECT
    public:
        explicit SessionTracker(QObject *parent = nullptr);

        // Where closed sessions are appended (empty = nowhere).
        void setLogPath(const QString &path)
        {
            logPath_ = path;
        }
        void setSilence(int seconds)
        {
            silence_ = seconds;
        }

        // Records a step for a DS IP; starts a new session if the last one is closed or silent for too long.
        const Session &record(const QString &ip, SessionStep step);
        // Closes sessions that have been silent for the silence period (call it every few seconds).
        void tick(const QDateTime &now = QDateTime::currentDateTimeUtc());
        // Closes every open session (app stop).
        void closeAll();

        const QList<Session> &sessions() const
        {
            return sessions_;
        }
        const Session *session(int id) const;
        // The open session of a DS address, or nullptr.
        const Session *openSession(const QString &ip) const;
        QDateTime lastSeen(const QString &code) const
        {
            return seen_.value(code);
        }

    signals:
        void stepRecorded(int sessionId, const Net::SessionStep &step);
        void sessionChanged(int sessionId);

    private:
        void close(Session &s);

        QList<Session> sessions_; // oldest first
        QMap<QString, QDateTime> seen_;
        QString logPath_;
        int silence_ = 60;
        int nextId_ = 1;
    };
}

#endif
