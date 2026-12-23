// SPDX-License-Identifier: GPL-3.0-or-later
#include "anticheat.h"

#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>

namespace {

QString tool()
{
    return qEnvironmentVariable("RAYE_EAC_STATUS", QStringLiteral("/usr/bin/raye-eac-status"));
}

const QString verdict = QStringLiteral("eac-v2");

} // namespace

AntiCheatCheck::AntiCheatCheck(QObject *parent)
    : QObject(parent)
{
    refresh();
}

AntiCheatCheck::~AntiCheatCheck()
{
    // the page closed before the answer came
    if (!m_process)
        return;
    m_process->disconnect(this);
    m_process->kill();
    m_process->waitForFinished(1000);
}

bool AntiCheatCheck::installed() const
{
    // for root, a file that is not there counts as executable too
    const QFileInfo file(tool());
    return file.isFile() && file.isExecutable();
}

bool AntiCheatCheck::legacy() const
{
    return !QFileInfo::exists(qEnvironmentVariable("RAYE_EAC_EFI", QStringLiteral("/sys/firmware/efi")));
}

bool AntiCheatCheck::ready() const
{
    if (!m_done)
        return false;
    for (const QString &value : m_lines) {
        if (value != QLatin1String("ok"))
            return false;
    }
    return true;
}

QString AntiCheatCheck::state(const QString &line) const
{
    return m_lines.value(line);
}

void AntiCheatCheck::setReport(const QByteArray &text)
{
    static const QRegularExpression row(QStringLiteral("^([a-z0-9.-]+)\\s+(ok|no)$"));
    m_lines.clear();
    bool ended = false;
    for (const QString &line : QString::fromUtf8(text).split(QLatin1Char('\n'))) {
        ended |= line.startsWith(verdict + QLatin1Char(':'));
        const QRegularExpressionMatch match = row.match(line);
        if (match.hasMatch())
            m_lines.insert(match.captured(1), match.captured(2));
    }
    // half an answer is no answer
    m_done = ended && !m_lines.isEmpty();
    if (!m_done)
        m_lines.clear();
    Q_EMIT changed();
}

void AntiCheatCheck::refresh()
{
    if (m_process || !installed())
        return;
    m_process = new QProcess(this);
    connect(m_process, &QProcess::finished, this, [this] { finish(m_process->readAllStandardOutput()); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish({});
    });
    m_process->start(tool(), QStringList());
    Q_EMIT changed();
}

void AntiCheatCheck::finish(const QByteArray &text)
{
    m_process->deleteLater();
    m_process = nullptr;
    setReport(text);
}
