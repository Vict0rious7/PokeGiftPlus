/*
 * This file is part of PokeGiftPlus.
 * Small shared widgets: page titles, drop zones, copyable values, theme.
 */

#ifndef FORM_WIDGETS_HPP
#define FORM_WIDGETS_HPP

#include <QFrame>
#include <QLabel>
#include <QStringList>

class QBoxLayout;
class QVBoxLayout;

namespace Ui
{
    // Big bold title + an intro paragraph, added to a layout.
    void addHeader(QVBoxLayout *layout, const QString &title, const QString &intro = {});
    QLabel *paragraph(const QString &text, QWidget *parent = nullptr);
    // Smaller, dimmed text (not "small": a macro in the Windows headers).
    QLabel *note(const QString &text, QWidget *parent = nullptr);
    QFrame *line();
    // Opens links in the browser (rich-text label).
    QLabel *link(const QString &url, const QString &text);
    // A row with a selectable value and a Copy button.
    QWidget *copyRow(QLabel *value, const QString &copyText = {});
    void copyToClipboard(const QString &text);

    // Auto / dark / light on the Fusion style, like PokeFinderPlus. Falls back to an explicit dark palette where the
    // platform can't switch (offscreen, some Linux desktops).
    void applyTheme(const QString &theme);
    // After a theme change: stylesheets using palette(...) and rich-text labels (links) are resolved again.
    void refreshStyles(QWidget *root);
    // Links readable on the current background (some dark palettes keep a dark blue).
    void fixLinkColors();
    bool isDark();
    // Colours that read well in both themes.
    QColor okColor();
    QColor failColor();
    QColor warnColor();

    // Accepts dropped files (and folders); shows a dashed frame.
    class DropZone : public QFrame
    {
        Q_OBJECT
    public:
        DropZone(const QString &text, QWidget *parent = nullptr);
        void setText(const QString &text);

    signals:
        void dropped(const QStringList &paths);

    protected:
        void dragEnterEvent(QDragEnterEvent *event) override;
        void dragLeaveEvent(QDragLeaveEvent *event) override;
        void dropEvent(QDropEvent *event) override;

    private:
        void setHover(bool hover);
        QLabel *label_;
    };
}

#endif
