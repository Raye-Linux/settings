// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Title bars and borders: the caption buttons and the
// line around windows. The side and the order of the buttons are KWin's own
// (kwinrc [org.kde.kdecoration2] ButtonsOnLeft, ButtonsOnRight), which GTK
// apps follow too; the rest is Raye's window decoration (rayerc [Windeco]).
#pragma once

#include <KConfigWatcher>
#include <KSharedConfig>
#include <QColor>
#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class WindowFrames : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // the installed decoration knows ButtonStyle and the rest, and draws the windows
    Q_PROPERTY(bool rayeFrames READ rayeFrames NOTIFY changed)
    // "right" or "left"
    Q_PROPERTY(QString side READ side WRITE setSide NOTIFY changed)
    // "minimize", "maximize" and "close", as they sit from left to right
    Q_PROPERTY(QStringList order READ order WRITE setOrder NOTIFY changed)
    // those of them that windows show; Close always
    Q_PROPERTY(QStringList shownButtons READ shownButtons NOTIFY changed)
    // "auto" (the desktop style's), "wide", "round", "dots" or "glass"
    Q_PROPERTY(QString buttonStyle READ buttonStyle WRITE setButtonStyle NOTIFY changed)
    // what "auto" is now
    Q_PROPERTY(QString drawnStyle READ drawnStyle NOTIFY changed)
    // "small", "medium" (the style's own sizes), "large" or "custom"
    Q_PROPERTY(QString size READ size WRITE setSize NOTIFY changed)
    // in px at 100 %; the style's own until another is chosen
    Q_PROPERTY(int buttonWidth READ buttonWidth WRITE setButtonWidth NOTIFY changed)
    Q_PROPERTY(int buttonHeight READ buttonHeight WRITE setButtonHeight NOTIFY changed)
    Q_PROPERTY(int signSize READ signSize WRITE setSignSize NOTIFY changed)
    Q_PROPERTY(int titleBarHeight READ titleBarHeight WRITE setTitleBarHeight NOTIFY changed)
    Q_PROPERTY(bool wideClose READ wideClose WRITE setWideClose NOTIFY changed)
    // no colour chosen: Close keeps its own red
    Q_PROPERTY(bool ownCloseColor READ ownCloseColor WRITE setOwnCloseColor NOTIFY changed)
    Q_PROPERTY(QColor closeColor READ closeColor WRITE setCloseColor NOTIFY changed)
    Q_PROPERTY(int borderWidth READ borderWidth WRITE setBorderWidth NOTIFY changed)
    // "auto", "accent" or "custom", and the colour chosen for "custom"
    Q_PROPERTY(QString borderColorMode READ borderColorMode WRITE setBorderColorMode NOTIFY changed)
    Q_PROPERTY(QColor borderColor READ borderColor WRITE setBorderColor NOTIFY changed)

public:
    explicit WindowFrames(QObject *parent = nullptr);

    bool rayeFrames() const;
    QString side() const;
    void setSide(const QString &side);
    QStringList order() const;
    void setOrder(const QStringList &order);
    QStringList shownButtons() const;
    // "minimize" or "maximize", away from every window or back again
    Q_INVOKABLE void showButton(const QString &name, bool shown);
    QString buttonStyle() const;
    void setButtonStyle(const QString &style);
    QString drawnStyle() const;
    QString size() const;
    void setSize(const QString &size);
    int buttonWidth() const;
    void setButtonWidth(int width);
    int buttonHeight() const;
    void setButtonHeight(int height);
    int signSize() const;
    void setSignSize(int size);
    int titleBarHeight() const;
    void setTitleBarHeight(int height);
    bool wideClose() const;
    void setWideClose(bool wide);
    bool ownCloseColor() const;
    void setOwnCloseColor(bool own);
    QColor closeColor() const;
    void setCloseColor(const QColor &color);
    // every choice of this page away: the desktop style's own again
    Q_INVOKABLE void reset();

    int borderWidth() const;
    void setBorderWidth(int width);
    QString borderColorMode() const;
    void setBorderColorMode(const QString &mode);
    QColor borderColor() const;
    void setBorderColor(const QColor &color);

    // The letters of kwinrc. Other buttons a person added (the menu, "keep
    // above") stay on their side, outside the three.
    static QStringList orderIn(const QString &left, const QString &right);
    static std::pair<QString, QString> lettersFor(const QString &left, const QString &right, const QString &side, const QStringList &order);

    // the sizes the decoration draws a style with (style/kdecoration, buttonSizes)
    struct Sizes {
        int width = 0;
        int height = 0;
        int sign = 0;
        int bar = 0;
        bool operator==(const Sizes &) const = default;
    };
    static Sizes ownSizes(const QString &style, bool glassLook);

    static constexpr int widestBorder = 6;

Q_SIGNALS:
    void changed();

private:
    QString letters(const char *key) const;
    void writeRow(const QString &side, const QStringList &row);
    void writeButtons(const QString &side, const QStringList &order);
    bool glassLook() const;
    // what rayerc has: 0 where the style's own size is used
    Sizes chosenSizes() const;
    void writeSizes(const Sizes &sizes);
    void writeFrame(const char *key, const QVariant &value);
    void applyNow();

    KSharedConfigPtr m_kwinrc;
    KSharedConfigPtr m_rayerc;
    KSharedConfigPtr m_shellrc;
    KConfigWatcher::Ptr m_kwinWatcher;
    KConfigWatcher::Ptr m_rayeWatcher;
    KConfigWatcher::Ptr m_shellWatcher;
};
