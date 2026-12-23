// SPDX-License-Identifier: GPL-3.0-or-later
#include "readerwatch.h"

ReaderWatch::ReaderWatch(QObject *parent)
    : QObject(parent)
    , m_on(QAccessible::isActive())
{
    QAccessible::installActivationObserver(this);
}

ReaderWatch::~ReaderWatch()
{
    QAccessible::removeActivationObserver(this);
}

void ReaderWatch::accessibilityActiveChanged(bool active)
{
    if (active == m_on)
        return;
    m_on = active;
    Q_EMIT onChanged();
}
