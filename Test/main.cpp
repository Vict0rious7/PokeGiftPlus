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
#include <QTest>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setStyle(QStringLiteral("fusion"));
    int status = 0;
    {
        ProtocolTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        LibraryTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        NetTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        ReplayTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        GameSpyTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        FormTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    return status;
}
