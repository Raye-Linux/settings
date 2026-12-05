// SPDX-License-Identifier: GPL-3.0-or-later
#include "hyprlandshell.h"

#include <QProcess>
#include <QStandardPaths>

namespace {
constexpr int pkexecDismissed = 126;
} // namespace

HyprlandShell::HyprlandShell(QObject *parent)
    : QObject(parent)
    , m_tool{QStringLiteral("raye-hyprland-config")}
    , m_helper{QStringLiteral("pkexec"), QStringLiteral(RAYE_LIBEXECDIR "/dms-setup")}
    , m_dmsProgram(QStringLiteral("dms"))
{
    refresh();
}

void HyprlandShell::setCommands(const QStringList &tool, const QStringList &helper, const QString &dmsProgram)
{
    m_tool = tool;
    m_helper = helper;
    m_dmsProgram = dmsProgram;
    refresh();
}

void HyprlandShell::refresh()
{
    QProcess p;
    p.start(m_tool.value(0), m_tool.mid(1) << QStringLiteral("shell"));
    const bool ran = p.waitForFinished(2000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    const QString shell = ran ? QString::fromUtf8(p.readAllStandardOutput()).trimmed() : QString();
    m_supported = shell == QLatin1String("raye") || shell == QLatin1String("dms");
    m_dms = shell == QLatin1String("dms");
    Q_EMIT changed();
}

void HyprlandShell::run(const QStringList &command, std::function<void(int)> done)
{
    auto *process = new QProcess(this);
    process->setStandardInputFile(QProcess::nullDevice());
    process->setStandardOutputFile(QProcess::nullDevice());
    process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        done(status == QProcess::NormalExit ? code : -1);
    });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        done(-1);
    });
    process->start(command.value(0), command.mid(1));
}

bool HyprlandShell::setDms(bool on)
{
    if (!m_busy.isEmpty() || !m_supported || on == m_dms)
        return false;
    if (!on || !QStandardPaths::findExecutable(m_dmsProgram).isEmpty()) {
        use(on);
        return true;
    }
    m_busy = QStringLiteral("installing");
    Q_EMIT changed();
    run(m_helper + QStringList{QStringLiteral("install")}, [this](int code) {
        if (code == 0)
            use(true);
        else
            finish(false, code == pkexecDismissed);
    });
    return true;
}

void HyprlandShell::use(bool on)
{
    m_busy = QStringLiteral("switching");
    Q_EMIT changed();
    run(m_tool + QStringList{QStringLiteral("shell"), on ? QStringLiteral("dms") : QStringLiteral("raye")},
        [this](int code) { finish(code == 0, false); });
}

void HyprlandShell::finish(bool ok, bool dismissed)
{
    m_busy.clear();
    refresh();
    Q_EMIT finished(ok, dismissed);
}
