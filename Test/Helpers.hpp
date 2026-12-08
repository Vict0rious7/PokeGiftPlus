/*
 * This file is part of PokeGiftPlus.
 */

#ifndef TEST_HELPERS_HPP
#define TEST_HELPERS_HPP

#include <Core/Util/Bytes.hpp>
#include <QByteArray>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

inline QJsonObject vectors(const char *name)
{
    QFile f(QStringLiteral(VECTORS_DIR "/") + QString::fromLatin1(name));
    if (!f.open(QIODevice::ReadOnly))
    {
        qFatal("missing vector file %s", name);
    }
    return QJsonDocument::fromJson(f.readAll()).object();
}

inline Bytes hexBytes(const QJsonValue &v)
{
    return Util::fromHex(v.toString().toStdString());
}

inline QByteArray toQ(const Bytes &b)
{
    return QByteArray(reinterpret_cast<const char *>(b.data()), static_cast<qsizetype>(b.size()));
}

inline QString hex(const Bytes &b)
{
    return QString::fromStdString(Util::toHex(b));
}

#endif
