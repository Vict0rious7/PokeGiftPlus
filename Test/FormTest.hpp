/*
 * This file is part of PokeGiftPlus.
 * The window on an empty data folder, and the Live diagnosis rules.
 */

#ifndef FORMTEST_HPP
#define FORMTEST_HPP

#include <QObject>

class FormTest : public QObject
{
    Q_OBJECT
private slots:
    void freshInstall();
    void diagnosis();
    void chooseByClick();
};

#endif
