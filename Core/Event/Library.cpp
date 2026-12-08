/*
 * This file is part of PokeGiftPlus.
 */

#include "Library.hpp"
#include <Core/Event/Zip.hpp>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace Event
{
    namespace
    {
        Bytes toBytes(const QByteArray &a)
        {
            return Bytes(a.begin(), a.end());
        }

        QJsonArray toArray(const std::vector<std::string> &v)
        {
            QJsonArray a;
            for (const auto &s : v)
            {
                a.append(QString::fromStdString(s));
            }
            return a;
        }

        bool writeJson(const QString &path, const QJsonDocument &doc)
        {
            QSaveFile f(path);
            if (!f.open(QIODevice::WriteOnly))
            {
                return false;
            }
            f.write(doc.toJson(QJsonDocument::Indented));
            return f.commit();
        }

        QJsonDocument readJson(const QString &path)
        {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
            {
                return {};
            }
            return QJsonDocument::fromJson(f.readAll());
        }
    }

    QString extensionFor(const std::string &format)
    {
        return QString::fromStdString(format);
    }

    QJsonObject toJson(const Parsed &p)
    {
        QJsonObject content { { "kind", QString::fromStdString(p.content.kind) },
                              { "species", p.content.species ? QJsonValue(*p.content.species) : QJsonValue() },
                              { "item", p.content.item ? QJsonValue(*p.content.item) : QJsonValue() },
                              { "label", QString::fromStdString(p.content.label) } };
        QJsonObject o { { "format", QString::fromStdString(p.format) },
                        { "gen", p.gen },
                        { "title", QString::fromStdString(p.title) },
                        { "card_id", p.cardId ? QJsonValue(*p.cardId) : QJsonValue() },
                        { "content", content },
                        { "games", toArray(p.games) },
                        { "langs", p.langs ? QJsonValue(toArray(*p.langs)) : QJsonValue() },
                        { "payload_sha1", QString::fromStdString(p.payloadSha1) } };
        if (!p.downloadText.empty())
        {
            o["download_text"] = QString::fromStdString(p.downloadText);
        }
        return o;
    }

    QString LibraryEvent::fileName() const
    {
        return sha1 + "." + extensionFor(parsed.format);
    }

    Library::Library(const QString &dataDir) : dir_(dataDir)
    {
    }

    bool Library::load(QString *error)
    {
        events_.clear();
        armed_.clear();
        settings_ = {};
        QDir d(dir_);
        if (!d.mkpath(QStringLiteral("events")))
        {
            if (error)
                *error = QStringLiteral("Can't create the data folder %1").arg(QDir::toNativeSeparators(dir_));
            return false;
        }
        const QJsonArray meta = readJson(d.filePath("library.json")).object().value("events").toArray();
        for (const auto &v : meta)
        {
            const QJsonObject o = v.toObject();
            const QString sha1 = o.value("sha1").toString();
            const QString file = o.value("file").toString();
            QFile f(d.filePath("events/" + file));
            if (sha1.isEmpty() || !f.open(QIODevice::ReadOnly))
            {
                continue;
            }
            const QByteArray data = f.readAll();
            auto result = parse(file.toStdString(), toBytes(data));
            if (!result.parsed)
            {
                continue;
            }
            LibraryEvent e;
            e.sha1 = sha1;
            e.originalName = o.value("name").toString(file);
            e.added = QDateTime::fromString(o.value("added").toString(), Qt::ISODate);
            e.parsed = *result.parsed;
            events_.append(e);
        }
        // Files in events/ that library.json doesn't list (it was lost or the app stopped mid-import).
        for (const QFileInfo &info : QDir(d.filePath("events")).entryInfoList(QDir::Files))
        {
            const QString sha1 = info.completeBaseName().toLower();
            if (sha1.size() != 40 || find(sha1))
            {
                continue;
            }
            QFile f(info.filePath());
            if (!f.open(QIODevice::ReadOnly))
            {
                continue;
            }
            auto result = parse(info.fileName().toStdString(), toBytes(f.readAll()));
            if (result.parsed)
            {
                events_.append(LibraryEvent { sha1, info.fileName(), info.birthTime().toUTC(), *result.parsed });
            }
        }
        const QJsonObject state = readJson(d.filePath("state.json")).object();
        const QJsonObject armed = state.value("armed").toObject();
        for (auto it = armed.begin(); it != armed.end(); ++it)
        {
            if (find(it.value().toString()))
            {
                armed_[it.key().toUpper()] = it.value().toString();
            }
        }
        settings_ = state.value("settings").toObject();
        return true;
    }

    const LibraryEvent *Library::find(const QString &key) const
    {
        const QString k = key.toLower();
        if (k.size() < 6)
        {
            return nullptr;
        }
        const LibraryEvent *found = nullptr;
        for (const auto &e : events_)
        {
            if (e.sha1 == k)
            {
                return &e;
            }
            if (e.sha1.startsWith(k))
            {
                if (found)
                {
                    return nullptr; // ambiguous
                }
                found = &e;
            }
        }
        return found;
    }

    ImportResult Library::importPaths(const QStringList &paths)
    {
        ImportResult result;
        for (const QString &path : paths)
        {
            QFileInfo info(path);
            if (info.isDir())
            {
                QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext())
                {
                    const QString file = it.next();
                    importFile(file, QDir(path).relativeFilePath(file), result);
                }
            }
            else
            {
                importFile(path, info.fileName(), result);
            }
        }
        return result;
    }

    void Library::importFile(const QString &path, const QString &shownName, ImportResult &result)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
        {
            result.skipped.append({ shownName, QStringLiteral("can't be read: %1").arg(f.errorString()) });
            return;
        }
        if (f.size() > 64 * 1024 * 1024)
        {
            result.skipped.append({ shownName, QStringLiteral("too large to be an event file or an event pack") });
            return;
        }
        const QByteArray data = f.readAll();
        if (shownName.endsWith(".zip", Qt::CaseInsensitive))
        {
            ImportResult inner = importData(shownName, data);
            result.added += inner.added;
            result.skipped += inner.skipped;
            return;
        }
        importOne(shownName, data, result);
    }

    ImportResult Library::importData(const QString &name, const QByteArray &data)
    {
        ImportResult result;
        if (name.endsWith(".zip", Qt::CaseInsensitive))
        {
            std::string error;
            auto entries = readZip(toBytes(data), error);
            if (!entries)
            {
                result.skipped.append({ name, QString::fromStdString(error) });
                return result;
            }
            for (const auto &e : *entries)
            {
                const QString entryName = QString::fromStdString(e.name);
                const QString shown = name + "/" + entryName;
                const QString base = QFileInfo(entryName).fileName();
                if (base.startsWith('.') || entryName.startsWith("__MACOSX/"))
                {
                    continue; // macOS metadata
                }
                if (formatFor(base.toStdString()).empty())
                {
                    // Readme files and the like: only say so for files that look like events.
                    if (!base.endsWith(".txt", Qt::CaseInsensitive) && !base.endsWith(".md", Qt::CaseInsensitive))
                    {
                        result.skipped.append({ shown, QString::fromStdString(parse(base.toStdString(), {}).reason) });
                    }
                    continue;
                }
                if (!e.error.empty())
                {
                    result.skipped.append({ shown, QString::fromStdString(e.error) });
                    continue;
                }
                importOne(shown, QByteArray(reinterpret_cast<const char *>(e.data.data()), static_cast<qsizetype>(e.data.size())), result);
            }
            return result;
        }
        importOne(name, data, result);
        return result;
    }

    void Library::importOne(const QString &name, const QByteArray &data, ImportResult &result)
    {
        const QString base = QFileInfo(name).fileName();
        auto parsed = parse(base.toStdString(), toBytes(data));
        if (!parsed.parsed)
        {
            result.skipped.append({ name, QString::fromStdString(parsed.reason) });
            return;
        }
        const QString sha1 = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
        for (const auto &e : events_)
        {
            if (e.sha1 == sha1)
            {
                result.skipped.append({ name, QStringLiteral("already in your library as \"%1\"").arg(e.title()) });
                return;
            }
            // A .pcd and the .myg made from it serve the same bytes: keep one.
            if (e.parsed.gen == 4 && parsed.parsed->gen == 4 && e.parsed.payloadSha1 == parsed.parsed->payloadSha1)
            {
                result.skipped.append({ name, QStringLiteral("the same gift is already in your library as \"%1\" (.%2)")
                                                  .arg(e.title(), QString::fromStdString(e.parsed.format)) });
                return;
            }
        }
        LibraryEvent e;
        e.sha1 = sha1;
        e.originalName = base;
        e.added = QDateTime::currentDateTimeUtc();
        e.parsed = *parsed.parsed;
        QSaveFile f(QDir(dir_).filePath("events/" + e.fileName()));
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
        {
            result.skipped.append({ name, QStringLiteral("can't be saved in the data folder: %1").arg(f.errorString()) });
            return;
        }
        events_.append(e);
        saveLibrary();
        result.added.append(e);
    }

    QStringList Library::remove(const QString &sha1)
    {
        QStringList codes = codesArmedWith(sha1);
        for (const auto &c : codes)
        {
            armed_.remove(c);
        }
        for (int i = 0; i < events_.size(); i++)
        {
            if (events_[i].sha1 == sha1)
            {
                QFile::remove(QDir(dir_).filePath("events/" + events_[i].fileName()));
                events_.removeAt(i);
                break;
            }
        }
        saveLibrary();
        saveState();
        return codes;
    }

    QStringList Library::codesArmedWith(const QString &sha1) const
    {
        QStringList codes;
        for (auto it = armed_.begin(); it != armed_.end(); ++it)
        {
            if (it.value() == sha1)
            {
                codes.append(it.key());
            }
        }
        return codes;
    }

    QString Library::whyNot(const LibraryEvent &event, const QString &code)
    {
        auto game = parseCode(code.toStdString());
        if (!game)
        {
            return QStringLiteral("%1 isn't a game code this app knows").arg(code);
        }
        return QString::fromStdString(whyNotCompatible(event.parsed, *game));
    }

    QString Library::arm(const QString &code, const QString &sha1)
    {
        const QString c = code.toUpper();
        if (!parseCode(c.toStdString()))
        {
            return QStringLiteral("%1 isn't a game code this app knows").arg(code);
        }
        if (sha1.isEmpty())
        {
            armed_.remove(c);
            saveState();
            return {};
        }
        const LibraryEvent *e = find(sha1);
        if (!e)
        {
            return QStringLiteral("no event %1 in the library").arg(sha1);
        }
        const QString why = whyNot(*e, c);
        if (!why.isEmpty())
        {
            return why;
        }
        armed_[c] = e->sha1;
        if (!saveState())
        {
            return QStringLiteral("the choice can't be saved in the data folder");
        }
        return {};
    }

    std::optional<Wfc::ArmedEvent> Library::armedFor(const QString &code) const
    {
        const LibraryEvent *e = find(armed_.value(code.toUpper()));
        if (!e)
        {
            return std::nullopt;
        }
        QFile f(QDir(dir_).filePath("events/" + e->fileName()));
        if (!f.open(QIODevice::ReadOnly))
        {
            return std::nullopt;
        }
        return Wfc::ArmedEvent { e->id().toStdString(), e->parsed.format, toBytes(f.readAll()), e->parsed };
    }

    void Library::setSettings(const QJsonObject &settings)
    {
        settings_ = settings;
        saveState();
    }

    bool Library::saveLibrary() const
    {
        QJsonArray list;
        for (const auto &e : events_)
        {
            QJsonObject o = toJson(e.parsed);
            o["sha1"] = e.sha1;
            o["file"] = e.fileName();
            o["name"] = e.originalName;
            o["added"] = e.added.toString(Qt::ISODate);
            list.append(o);
        }
        return writeJson(QDir(dir_).filePath("library.json"), QJsonDocument(QJsonObject { { "version", 1 }, { "events", list } }));
    }

    bool Library::saveState() const
    {
        QJsonObject armed;
        for (auto it = armed_.begin(); it != armed_.end(); ++it)
        {
            armed[it.key()] = it.value();
        }
        return writeJson(QDir(dir_).filePath("state.json"),
                         QJsonDocument(QJsonObject { { "version", 1 }, { "armed", armed }, { "settings", settings_ } }));
    }
}
