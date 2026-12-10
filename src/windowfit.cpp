// SPDX-License-Identifier: GPL-3.0-or-later
#include "windowfit.h"

#include <cmath>

namespace {
QRect centred(QSize size, const QRect &workArea)
{
    if (!workArea.isValid())
        return QRect(QPoint(), size);
    QRect rect(QPoint(), size);
    rect.moveCenter(workArea.center());
    return rect;
}
}

namespace WindowSizing {

WindowFit fit(QSize preferred, QSize minimum, const QRect &workArea)
{
    if (!workArea.isValid())
        return {QRect(QPoint(), preferred.expandedTo(minimum)), false};
    const QSize room(int(std::floor(workArea.width() * maxShare)), int(std::floor(workArea.height() * maxShare)));
    if (preferred.width() <= room.width() && preferred.height() <= room.height())
        return {centred(preferred.expandedTo(minimum).boundedTo(workArea.size()), workArea), false};
    // a small screen: maximized, and a size inside the work area to come back to
    const QSize normal = preferred.boundedTo(room).expandedTo(minimum).boundedTo(workArea.size());
    return {centred(normal, workArea), true};
}

WindowFit settle(const WindowFit &fitted, QSize restored, bool restoredMaximized, bool chosen,
                 const QRect &workArea)
{
    if (restoredMaximized)
        return {fitted.geometry, true};
    if (!restored.isValid() || restored == fitted.geometry.size())
        return fitted;
    const QSize wanted = fitted.geometry.size();
    if (!chosen && (restored.width() < wanted.width() || restored.height() < wanted.height()))
        return fitted;
    const QSize size = workArea.isValid() ? restored.boundedTo(workArea.size()) : restored;
    return {centred(size, workArea), false};
}

}
