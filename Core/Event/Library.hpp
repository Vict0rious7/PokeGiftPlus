/*
 * This file is part of PokeGiftPlus.
 * The event library and the armed events, in the data folder (docs/DESIGN.md, "Data folder"):
 *   events/<sha1>.<ext>   imported event files, as imported
 *   library.json          parsed metadata (rebuilt from the files on load)
 *   state.json            armed event per game code, settings
 */

#ifndef EVENT_LIBRARY_HPP
#define EVENT_LIBRARY_HPP

#include <Core/Event/Formats.hpp>
#include <Core/Wfc/Dls1.hpp>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace Event
{
    struct LibraryEvent
    {
        QString sha1; // of the stored file (full hex)
        QString originalName; // file name as imported
        QDateTime added;
        Parsed parsed;

        QString id() const
        {
            return sha1.left(12);
        }
        // On one line (card titles can hold line breaks).
        QString title() const
        {
            return QString::fromStdString(parsed.title).replace('\n', ' ').simplified();
        }
        QString fileName() const; // <sha1>.<ext>
    };

    struct ImportResult
    {
        QList<LibraryEvent> added;
        QList<QPair<QString, QString>> skipped; // file name, plain reason
    };

    class Library
    {
    public:
        explicit Library(const QString &dataDir);

        // Reads library.json / state.json and the files; returns false with error if the folder can't be used.
        bool load(QString *error = nullptr);
        QString dataDir() const
        {
            return dir_;
        }

        const QList<LibraryEvent> &events() const
        {
            return events_;
        }
        // By full sha1, 12-char id or any unique sha1 prefix (at least 6 chars).
        const LibraryEvent *find(const QString &sha1OrPrefix) const;

        // Files, folders (recursively) and .zip files.
        ImportResult importPaths(const QStringList &paths);
        ImportResult importData(const QString &name, const QByteArray &data);
        // Deletes the file; codes that had it armed get nothing. Returns those codes.
        QStringList remove(const QString &sha1);

        // Armed events: code -> sha1.
        QMap<QString, QString> armed() const
        {
            return armed_;
        }
        QString armedSha1(const QString &code) const
        {
            return armed_.value(code.toUpper());
        }
        QStringList codesArmedWith(const QString &sha1) const;
        // Arms (or, with an empty sha1, disarms) an event for a code; returns the plain reason when it can't.
        QString arm(const QString &code, const QString &sha1);
        // What DLS1 needs for a code (reads the file), or nullopt.
        std::optional<Wfc::ArmedEvent> armedFor(const QString &code) const;
        // Plain reason why an event can't be armed for a code; empty if it can.
        static QString whyNot(const LibraryEvent &event, const QString &code);

        // Free-form settings kept in state.json ("settings" object).
        QJsonObject settings() const
        {
            return settings_;
        }
        void setSettings(const QJsonObject &settings);

    private:
        void importOne(const QString &name, const QByteArray &data, ImportResult &result);
        void importFile(const QString &path, const QString &shownName, ImportResult &result);
        bool saveLibrary() const;
        bool saveState() const;

        QString dir_;
        QList<LibraryEvent> events_;
        QMap<QString, QString> armed_;
        QJsonObject settings_;
    };

    // JSON form of a parsed event (used by library.json and the tests).
    QJsonObject toJson(const Parsed &parsed);
    QString extensionFor(const std::string &format);
}

#endif
