// SPDX-License-Identifier: GPL-3.0-or-later
// Gaming > Online games with anti-cheat: what raye-eac-status finds on this
// PC, line by line. It only reads: nothing here changes Secure Boot, keys
// or the way the PC starts, and it cannot say what a game's maker accepts.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class QProcess;

class AntiCheatCheck : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool installed READ installed CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // the check ended with an answer that can be read
    Q_PROPERTY(bool done READ done NOTIFY changed)
    // every line is there
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    // started the old way (no UEFI): Secure Boot cannot be on
    Q_PROPERTY(bool legacy READ legacy CONSTANT)

public:
    explicit AntiCheatCheck(QObject *parent = nullptr);
    ~AntiCheatCheck() override;

    bool installed() const;
    bool busy() const { return m_process != nullptr; }
    bool done() const { return m_done; }
    bool ready() const;
    bool legacy() const;

    // "ok", "no", or "" when the check did not say
    Q_INVOKABLE QString state(const QString &line) const;
    Q_INVOKABLE void refresh();
    void setReport(const QByteArray &text);

Q_SIGNALS:
    void changed();

private:
    void finish(const QByteArray &text);

    QHash<QString, QString> m_lines;
    QProcess *m_process = nullptr;
    bool m_done = false;
};
