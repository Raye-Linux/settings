// SPDX-License-Identifier: GPL-3.0-or-later
// What the accent picker of Personalization > Colors needs besides the
// accent itself: the colours of the background picture, the last colours
// used (raye-settingsrc [Colors] RecentAccents, at most eight), a colour
// taken from the screen (the window manager's own picker) and whether a
// colour can be read and seen in dark and light mode.
#pragma once

#include <QColor>
#include <QImage>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class AccentColors : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // the picture to take colours from; read in the background
    Q_PROPERTY(QUrl picture READ picture WRITE setPicture NOTIFY pictureChanged)
    Q_PROPERTY(QVariantList pictureColors READ pictureColors NOTIFY pictureColorsChanged)
    Q_PROPERTY(QVariantList recent READ recent NOTIFY recentChanged)
    // the compositor can pick a colour from the screen
    Q_PROPERTY(bool canPickFromScreen READ canPickFromScreen CONSTANT)
    Q_PROPERTY(bool picking READ picking NOTIFY pickingChanged)

public:
    explicit AccentColors(QObject *parent = nullptr);

    QUrl picture() const { return m_picture; }
    void setPicture(const QUrl &picture);
    QVariantList pictureColors() const { return m_pictureColors; }
    QVariantList recent() const;
    bool canPickFromScreen() const { return m_canPick; }
    bool picking() const { return m_picking; }

    Q_INVOKABLE void addRecent(const QColor &color);
    // the pointer becomes a dropper; picked() or nothing when it is cancelled
    Q_INVOKABLE void pickFromScreen();
    // "#2672d9", "2672d9", "#27d" or "27d"; an invalid colour for anything else
    Q_INVOKABLE static QColor fromText(const QString &text);
    // buttons and links of this colour are lost on the windows of that mode
    // (text on the colour is always readable: Raye picks white or dark)
    Q_INVOKABLE static bool hardToSee(const QColor &color, bool night);
    // the nearest shade of the colour that can be seen well
    Q_INVOKABLE static QColor readable(const QColor &color, bool night);

    // --- the parts the tests drive ---
    static constexpr int recentKept = 8;
    // the strongest different colours of a picture, the most used first
    static QList<QColor> colorsOf(const QImage &picture, int most = 6);
    static double contrast(const QColor &a, const QColor &b);

Q_SIGNALS:
    void pictureChanged();
    void pictureColorsChanged();
    void recentChanged();
    void pickingChanged();
    void picked(const QColor &color);
    // no answer that can be read; never when the person cancels
    void pickFailed();

private:
    QUrl m_picture;
    QVariantList m_pictureColors;
    bool m_canPick = false;
    bool m_picking = false;
};
