// SPDX-License-Identifier: GPL-3.0-or-later
// The size and place of the Settings window when it opens. The first time
// it is the size the launch screen needs, centred on the screen's work
// area; where that does not fit, the window opens maximized. Once the
// person has sized it, their size wins. A size saved before Settings sized
// its window this way is dropped when it is smaller than the page needs.
#pragma once

#include <QRect>
#include <QSize>

struct WindowFit {
    QRect geometry;
    bool maximized = false;
};

namespace WindowSizing {
// what the launch screen needs to show all its categories without a scroll
inline constexpr QSize preferred{1240, 860};
// the share of the work area a window takes before it opens maximized
inline constexpr double maxShare = 0.9;
// written next to a saved size: the person chose it, it is kept as it is
inline constexpr int savedVersion = 2;

WindowFit fit(QSize preferred, QSize minimum, const QRect &workArea);
// the window once the saved size is read: restored is the size the saved
// entries gave (the fitted size when nothing was saved for this screen)
WindowFit settle(const WindowFit &fitted, QSize restored, bool restoredMaximized, bool chosen,
                 const QRect &workArea);
}
