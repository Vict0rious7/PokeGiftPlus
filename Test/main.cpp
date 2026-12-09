/*
 * This file is part of PokeGiftPlus
 */

#include "FormTest.hpp"
#include "GameSpyTest.hpp"
#include "LibraryTest.hpp"
#include "NetTest.hpp"
#include "ProtocolTest.hpp"
#include "ReplayTest.hpp"
#include <QApplication>
#include <QDir>
#include <QTest>
#include <cstdio>

namespace
{
    // POKEGIFTPLUS_TEST_LOG_DIR=<dir>: each test class also writes its results to <dir>/<Class>.txt (CI prints them when
    // the tests fail: on the first Windows runs nothing the tests printed reached ctest's output).
    int run(QObject &test, int argc, char *argv[])
    {
        const QString dir = qEnvironmentVariable("POKEGIFTPLUS_TEST_LOG_DIR");
        if (dir.isEmpty())
            return QTest::qExec(&test, argc, argv);
        QDir().mkpath(dir);
        QStringList args;
        for (int i = 0; i < argc; i++)
            args << QString::fromLocal8Bit(argv[i]);
        const QString file = QDir(dir).filePath(QString::fromLatin1(test.metaObject()->className()) + ".txt");
        args << "-o" << file + ",txt" << "-o" << "-,txt";
        return QTest::qExec(&test, args);
    }
}

int main(int argc, char *argv[])
{
    // Unbuffered: a crash then still shows the lines printed so far.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    QApplication app(argc, argv);
    app.setStyle(QStringLiteral("fusion"));
    int status = 0;
    {
        ProtocolTest test;
        status |= run(test, argc, argv);
    }
    {
        LibraryTest test;
        status |= run(test, argc, argv);
    }
    {
        NetTest test;
        status |= run(test, argc, argv);
    }
    {
        ReplayTest test;
        status |= run(test, argc, argv);
    }
    {
        GameSpyTest test;
        status |= run(test, argc, argv);
    }
    {
        FormTest test;
        status |= run(test, argc, argv);
    }
    return status;
}
