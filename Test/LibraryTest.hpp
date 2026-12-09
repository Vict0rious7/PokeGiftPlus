/*
 * This file is part of PokeGiftPlus.
 * Event library on disk: import (files, zips, folders), rejection reasons, dedupe, arming, persistence.
 */

#ifndef LIBRARYTEST_HPP
#define LIBRARYTEST_HPP

#include <QObject>

class LibraryTest : public QObject
{
    Q_OBJECT
private slots:
    void importAndReject();
    void importZipAndFolder();
    void languageFromFolder();
    void armAndPersist();
    void removeDisarms();
    void sessionsGroupAndClose();
};

#endif
