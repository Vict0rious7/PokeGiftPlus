/*
 * This file is part of PokeGiftPlus.
 */

#include "Widgets.hpp"
#include <QApplication>
#include <QClipboard>
#include <QDragEnterEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMimeData>
#include <QPalette>
#include <QPushButton>
#include <QStyle>
#include <QStyleHints>
#include <QVBoxLayout>

namespace Ui
{
    namespace
    {
        bool forcedDark = false;

        QPalette darkPalette()
        {
            // Fusion's own dark palette (Qt 6), set by hand.
            QPalette p;
            const QColor window(0x32, 0x32, 0x32), base(0x24, 0x24, 0x24), text(0xF0, 0xF0, 0xF0), button(0x3C, 0x3C, 0x3C);
            p.setColor(QPalette::Window, window);
            p.setColor(QPalette::WindowText, text);
            p.setColor(QPalette::Base, base);
            p.setColor(QPalette::AlternateBase, QColor(0x2C, 0x2C, 0x2C));
            p.setColor(QPalette::ToolTipBase, window);
            p.setColor(QPalette::ToolTipText, text);
            p.setColor(QPalette::PlaceholderText, QColor(0xA0, 0xA0, 0xA0));
            p.setColor(QPalette::Text, text);
            p.setColor(QPalette::Button, button);
            p.setColor(QPalette::ButtonText, text);
            p.setColor(QPalette::BrightText, Qt::red);
            p.setColor(QPalette::Light, QColor(0x50, 0x50, 0x50));
            p.setColor(QPalette::Midlight, QColor(0x46, 0x46, 0x46));
            p.setColor(QPalette::Mid, QColor(0x2A, 0x2A, 0x2A));
            p.setColor(QPalette::Dark, QColor(0x1E, 0x1E, 0x1E));
            p.setColor(QPalette::Shadow, Qt::black);
            p.setColor(QPalette::Highlight, QColor(0x30, 0x8C, 0xC6));
            p.setColor(QPalette::HighlightedText, Qt::white);
            p.setColor(QPalette::Link, QColor(0x5E, 0xB4, 0xF0));
            p.setColor(QPalette::LinkVisited, QColor(0xB0, 0x8C, 0xE8));
            for (auto role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
            {
                p.setColor(QPalette::Disabled, role, QColor(0x80, 0x80, 0x80));
            }
            return p;
        }
    }

    void applyTheme(const QString &theme)
    {
        auto *hints = QGuiApplication::styleHints();
        if (theme == QLatin1String("dark"))
            hints->setColorScheme(Qt::ColorScheme::Dark);
        else if (theme == QLatin1String("light"))
            hints->setColorScheme(Qt::ColorScheme::Light);
        else
            hints->unsetColorScheme();

        const bool wantDark = theme == QLatin1String("dark");
        const bool wantLight = theme == QLatin1String("light");
        if (wantDark && hints->colorScheme() != Qt::ColorScheme::Dark)
        {
            QApplication::setPalette(darkPalette());
            forcedDark = true;
        }
        else if (forcedDark || (wantLight && hints->colorScheme() != Qt::ColorScheme::Light))
        {
            QApplication::setPalette(QApplication::style()->standardPalette());
            forcedDark = false;
        }
        fixLinkColors();
    }

    void fixLinkColors()
    {
        QPalette p = QApplication::palette();
        const bool dark = isDark();
        const QColor link = dark ? QColor(0x6C, 0xB8, 0xFF) : QColor(0x0B, 0x57, 0xD0);
        const QColor visited = dark ? QColor(0xC0, 0x9C, 0xF4) : QColor(0x6A, 0x3D, 0xB8);
        // macOS's dark palette keeps a light grey for alternate rows: white text on it is unreadable.
        const QColor base = p.color(QPalette::Base);
        const QColor alternate = dark && p.color(QPalette::AlternateBase).lightness() > base.lightness() + 40 ? base.lighter(125)
                                                                                                            : p.color(QPalette::AlternateBase);
        if (p.color(QPalette::Link) != link || p.color(QPalette::LinkVisited) != visited || p.color(QPalette::AlternateBase) != alternate)
        {
            p.setColor(QPalette::Link, link);
            p.setColor(QPalette::LinkVisited, visited);
            p.setColor(QPalette::AlternateBase, alternate);
            QApplication::setPalette(p);
        }
    }

    void refreshStyles(QWidget *root)
    {
        for (QWidget *w : root->findChildren<QWidget *>())
        {
            if (!w->styleSheet().isEmpty())
                w->setStyleSheet(w->styleSheet());
            if (auto *l = qobject_cast<QLabel *>(w); l && l->textFormat() != Qt::PlainText)
                l->setText(l->text());
        }
    }

    bool isDark()
    {
        const QPalette p = QApplication::palette();
        return p.color(QPalette::Window).lightness() < 128;
    }

    QColor okColor()
    {
        return isDark() ? QColor(0x6C, 0xD0, 0x7A) : QColor(0x1E, 0x7B, 0x34);
    }

    QColor failColor()
    {
        return isDark() ? QColor(0xFF, 0x7B, 0x72) : QColor(0xB4, 0x23, 0x18);
    }

    QColor warnColor()
    {
        return isDark() ? QColor(0xF0, 0xB4, 0x4C) : QColor(0x9A, 0x5B, 0x00);
    }

    void addHeader(QVBoxLayout *layout, const QString &title, const QString &intro)
    {
        auto *t = new QLabel(title);
        QFont f = t->font();
        f.setPointSizeF(f.pointSizeF() * 1.5);
        f.setBold(true);
        t->setFont(f);
        layout->addWidget(t);
        if (!intro.isEmpty())
        {
            layout->addWidget(paragraph(intro));
        }
    }

    QLabel *paragraph(const QString &text, QWidget *parent)
    {
        auto *l = new QLabel(text, parent);
        l->setWordWrap(true);
        l->setTextFormat(Qt::RichText);
        l->setOpenExternalLinks(true);
        l->setTextInteractionFlags(Qt::TextBrowserInteraction);
        return l;
    }

    QLabel *note(const QString &text, QWidget *parent)
    {
        auto *l = paragraph(text, parent);
        QFont f = l->font();
        f.setPointSizeF(f.pointSizeF() * 0.9);
        l->setFont(f);
        l->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
        return l;
    }

    QFrame *line()
    {
        auto *f = new QFrame;
        f->setFrameShape(QFrame::HLine);
        f->setFrameShadow(QFrame::Sunken);
        return f;
    }

    QLabel *link(const QString &url, const QString &text)
    {
        auto *l = new QLabel(QStringLiteral("<a href=\"%1\">%2</a>").arg(url, text.toHtmlEscaped()));
        l->setOpenExternalLinks(true);
        l->setTextInteractionFlags(Qt::TextBrowserInteraction);
        return l;
    }

    void copyToClipboard(const QString &text)
    {
        QGuiApplication::clipboard()->setText(text);
    }

    QWidget *copyRow(QLabel *value, const QString &copyText)
    {
        auto *w = new QWidget;
        auto *h = new QHBoxLayout(w);
        h->setContentsMargins(0, 0, 0, 0);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        h->addWidget(value);
        auto *copy = new QPushButton(QObject::tr("Copy"));
        copy->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        QObject::connect(copy, &QPushButton::clicked, w, [value, copyText, copy] {
            copyToClipboard(copyText.isEmpty() ? value->text() : copyText);
            copy->setText(QObject::tr("Copied"));
        });
        h->addWidget(copy);
        h->addStretch();
        return w;
    }

    DropZone::DropZone(const QString &text, QWidget *parent) : QFrame(parent), label_(new QLabel(text))
    {
        setAcceptDrops(true);
        setObjectName(QStringLiteral("dropZone"));
        setMinimumHeight(70);
        auto *l = new QVBoxLayout(this);
        label_->setAlignment(Qt::AlignCenter);
        label_->setWordWrap(true);
        l->addWidget(label_);
        setHover(false);
    }

    void DropZone::setText(const QString &text)
    {
        label_->setText(text);
    }

    void DropZone::setHover(bool hover)
    {
        setStyleSheet(QStringLiteral("QFrame#dropZone { border: 2px dashed %1; border-radius: 8px; }")
                          .arg(hover ? QStringLiteral("palette(highlight)") : QStringLiteral("palette(mid)")));
    }

    void DropZone::dragEnterEvent(QDragEnterEvent *event)
    {
        if (event->mimeData()->hasUrls())
        {
            event->acceptProposedAction();
            setHover(true);
        }
    }

    void DropZone::dragLeaveEvent(QDragLeaveEvent *)
    {
        setHover(false);
    }

    void DropZone::dropEvent(QDropEvent *event)
    {
        setHover(false);
        QStringList paths;
        for (const QUrl &u : event->mimeData()->urls())
        {
            if (u.isLocalFile())
            {
                paths << u.toLocalFile();
            }
        }
        if (!paths.isEmpty())
        {
            event->acceptProposedAction();
            emit dropped(paths);
        }
    }
}
