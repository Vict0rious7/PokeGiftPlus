/*
 * This file is part of PokeGiftPlus.
 */

#include "Profiles.hpp"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

namespace Net
{
    Profiles::Profiles(const QString &dataDir) : path_(QDir(dataDir).filePath("profiles.json"))
    {
    }

    void Profiles::load()
    {
        QFile f(path_);
        data_ = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    }

    bool Profiles::save() const
    {
        QSaveFile f(path_);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        f.write(QJsonDocument(data_).toJson(QJsonDocument::Indented));
        return f.commit();
    }

    QStringList Profiles::friendCodeGames()
    {
        return { "IRB", "IRA", "IRE", "IRD" };
    }

    QString Profiles::friendCode(const QString &prefix) const
    {
        return data_.value("friend_codes").toObject().value(prefix.left(3).toUpper()).toString();
    }

    QString Profiles::setFriendCode(const QString &game, const QString &typed)
    {
        const QString prefix = game.left(3).toUpper();
        if (!friendCodeGames().contains(prefix))
            return QStringLiteral("only Black, White, Black 2 and White 2 use a GameSpy profile");
        QJsonObject codes = data_.value("friend_codes").toObject();
        if (typed.trimmed().isEmpty())
        {
            codes.remove(prefix);
        }
        else
        {
            std::vector<std::string> ids { GameSpy::gen5GameId() };
            for (const QString &p : friendCodeGames())
                ids.push_back((p + "J").toStdString());
            const auto check = GameSpy::decodeFriendCode(typed.toStdString(), ids);
            if (!check.ok)
                return QString::fromStdString(check.error);
            codes[prefix] = QString::fromStdString(GameSpy::formatFriendCode(GameSpy::friendCode(check.profileId, check.gameId)));
        }
        data_["friend_codes"] = codes;
        return save() ? QString() : QStringLiteral("can't be saved in the data folder");
    }

    GameSpy::ProfileChoice Profiles::choose(const GameSpy::NasLogin &login)
    {
        const QString code = QString::fromStdString(login.gamecd).left(4).toUpper();
        const QString user = QString::fromStdString(login.userId);
        QJsonObject consoles = data_.value("consoles").toObject();
        QJsonObject games = consoles.value(user).toObject();
        GameSpy::ProfileChoice choice;
        QString fc = friendCode(code.left(3));
        if (!fc.isEmpty())
        {
            choice.profileId = static_cast<std::uint32_t>(fc.remove('-').toULongLong() & 0xFFFFFFFF);
            choice.source = "friend code";
        }
        else if (games.contains(code))
        {
            choice.profileId = static_cast<std::uint32_t>(games.value(code).toObject().value("profileid").toInteger());
            choice.source = "remembered";
        }
        else
        {
            choice.profileId = GameSpy::mintProfileId(login.userId, login.gsbrcd);
            choice.source = "new";
        }
        games[code] = QJsonObject { { "profileid", qint64(choice.profileId) }, { "source", QString::fromStdString(choice.source) } };
        consoles[user] = games;
        data_["consoles"] = consoles;
        save();
        return choice;
    }

    std::map<std::string, std::string> Profiles::fields(std::uint32_t profileId) const
    {
        std::map<std::string, std::string> out;
        const QJsonObject o = data_.value("profiles").toObject().value(QString::number(profileId)).toObject();
        for (auto it = o.begin(); it != o.end(); ++it)
            out[it.key().toStdString()] = it.value().toString().toStdString();
        return out;
    }

    void Profiles::setFields(std::uint32_t profileId, const std::map<std::string, std::string> &fields)
    {
        QJsonObject all = data_.value("profiles").toObject();
        QJsonObject o;
        for (const auto &[k, v] : fields)
            o[QString::fromStdString(k)] = QString::fromStdString(v);
        all[QString::number(profileId)] = o;
        data_["profiles"] = all;
        save();
    }

    int Profiles::rememberedCount() const
    {
        int n = 0;
        const QJsonObject consoles = data_.value("consoles").toObject();
        for (auto it = consoles.begin(); it != consoles.end(); ++it)
            n += int(it.value().toObject().size());
        return n;
    }
}
