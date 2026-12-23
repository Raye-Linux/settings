// SPDX-License-Identifier: GPL-3.0-or-later
// Whether another program (a screen reader) can read this window through
// the accessibility service. Password fields then keep their dots: a
// reader would say a shown password aloud.
#pragma once

#include <QAccessible>
#include <QObject>
#include <QtQml/qqmlregistration.h>

class ReaderWatch : public QObject, public QAccessible::ActivationObserver
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool on READ on NOTIFY onChanged)

public:
    explicit ReaderWatch(QObject *parent = nullptr);
    ~ReaderWatch() override;

    bool on() const { return m_on; }
    void accessibilityActiveChanged(bool active) override;

Q_SIGNALS:
    void onChanged();

private:
    bool m_on;
};
