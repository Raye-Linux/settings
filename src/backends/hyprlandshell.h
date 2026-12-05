// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <functional>

class HyprlandShell : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool supported READ supported NOTIFY changed)
    Q_PROPERTY(bool dms READ dms NOTIFY changed)
    Q_PROPERTY(QString busy READ busy NOTIFY changed)

public:
    explicit HyprlandShell(QObject *parent = nullptr);

    bool supported() const { return m_supported; }
    bool dms() const { return m_dms; }
    QString busy() const { return m_busy; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool setDms(bool on);

    void setCommands(const QStringList &tool, const QStringList &helper, const QString &dmsProgram);

Q_SIGNALS:
    void changed();
    void finished(bool ok, bool dismissed);

private:
    void run(const QStringList &command, std::function<void(int code)> done);
    void use(bool on);
    void finish(bool ok, bool dismissed);

    QStringList m_tool;
    QStringList m_helper;
    QString m_dmsProgram;
    bool m_supported = false;
    bool m_dms = false;
    QString m_busy;
};
