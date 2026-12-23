// SPDX-License-Identifier: GPL-3.0-or-later
// Every value that makes up a person's look, in one fixed table: the file,
// group and key it lives in, and what it may be. Saving, sharing, undoing
// and resetting a look (MyLook) all go through it. A value that is not in
// the table, or does not pass its check, is never written: a look file
// from somebody else can set nothing but these keys.
//
// A new setting of the look needs one line in Table (lookstore.cpp).
#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

namespace LookStore
{
// "file/group/key" -> the value as the file writes it. A key that is not
// there is not chosen: the look or the system decides.
using Values = QMap<QString, QString>;

// the parts of a look, each with a page: "look", "colors", "shapes",
// "taskbar", "start", "windows", "icons"
QStringList parts();
bool isPart(const QString &part);

// what is chosen now; an empty part is all of them
Values read(const QString &part = QString());
// makes the part exactly this: a key missing from values goes back to its
// default. Unknown keys and values that fail their check are left out.
void write(const Values &values, const QString &part = QString());

// only the known keys whose value passes its check
Values checked(const Values &values);
bool isAllowed(const QString &id, const QString &value);
// tells the window manager to read its files again
void tellCompositor();
}
