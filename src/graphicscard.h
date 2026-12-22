// SPDX-License-Identifier: GPL-3.0-or-later
// Whether this PC has a graphics card with a 3D driver. Without one (a
// virtual machine without 3D, safe graphics) the processor does the work
// of OpenGL, and Settings opens faster, scrolls smoother and takes less
// memory when Qt draws the pages itself.

#pragma once

#include <QString>

namespace GraphicsCard
{
bool present(const QString &sysfs = QStringLiteral("/sys"));

// Call it before the first window. QT_QUICK_BACKEND still decides.
void chooseRenderer(bool card = present());
}
