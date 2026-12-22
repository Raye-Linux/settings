// SPDX-License-Identifier: GPL-3.0-or-later
#include "updatestatus.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

#include <algorithm>

namespace {

void callLogind(std::function<void(bool)> done)
{
    // interactive: polkit may still ask, as it does for the lock screen
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"),
                                              QStringLiteral("/org/freedesktop/login1"),
                                              QStringLiteral("org.freedesktop.login1.Manager"),
                                              QStringLiteral("Reboot"));
    msg << true;
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg));
    QObject::connect(watch, &QDBusPendingCallWatcher::finished, watch, [done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        done(!w->isError());
    });
}

// Plasma's own restart first, so apps get to save their work; logind
// when there is no Plasma session to ask (or it refuses).
void requestRestart(std::function<void(bool)> done)
{
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.Shutdown"), QStringLiteral("/Shutdown"),
                                              QStringLiteral("org.kde.Shutdown"), QStringLiteral("logoutAndReboot"));
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg));
    QObject::connect(watch, &QDBusPendingCallWatcher::finished, watch, [done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError())
            callLogind(done);
        else
            done(true);
    });
}

// When this PC started, seconds since 1970; 0 when it cannot be told.
qint64 startTime()
{
    QFile f(QStringLiteral("/proc/stat"));
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith("btime "))
            return line.mid(6).trimmed().toLongLong();
    }
    return 0;
}

} // namespace

UpdateStatus::UpdateStatus(const QString &path, QObject *parent)
    : QObject(parent)
    , m_path(path)
    , m_startedAt(startTime())
    , m_restart(requestRestart)
{
    // the file is replaced on every write, so watch the folder too
    watchStateFolder();
    reloadChannel();
    if (QFile::exists(path))
        m_watcher.addPath(path);
    m_watcher.addPath(QFileInfo(m_rebootRequiredPath).absolutePath());
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &dir) {
        if (dir == m_watchedFolder) {
            // the state folder may have just been made: watch it instead
            watchStateFolder();
            reload();
        } else {
            checkRebootRequired();
        }
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &UpdateStatus::reload);
    // while a press waits for its answer the file is read every second too:
    // an answer must never depend on a watch alone
    m_checkPoll.setInterval(CheckPoll);
    connect(&m_checkPoll, &QTimer::timeout, this, &UpdateStatus::reload);
    m_checkStart.setSingleShot(true);
    connect(&m_checkStart, &QTimer::timeout, this, [this] {
        if (!m_checkRequested || m_sawChecking)
            return;
        reload();
        if (!m_checkRequested)
            return;
        // the press was joined to a check that ended just before it, or the
        // check never began: an answer from the last minutes is the answer
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        endCheck(m_checked > 0 && now - m_checked < 15 * 60 ? QString() : QStringLiteral("no-start"));
    });
    reload();
}

UpdateStatus::~UpdateStatus()
{
    stopIpc();
}

void UpdateStatus::setRustDaemonPath(const QString &path)
{
    if (m_rustDaemonPath == path && m_rustDaemonOverridden)
        return;
    stopIpc();
    m_rustDaemonPath = path;
    m_rustDaemonOverridden = true;
    Q_EMIT changed();
}

void UpdateStatus::setRustDaemonArguments(const QStringList &args)
{
    if (m_rustDaemonArgs == args)
        return;
    stopIpc();
    m_rustDaemonArgs = args;
}

bool UpdateStatus::rustIpcAvailable() const
{
    return shouldUseRustIpc();
}

bool UpdateStatus::shouldUseRustIpc() const
{
    if (m_rustDaemonPath.isEmpty())
        return false;
    if (m_toolPathOverridden && !m_rustDaemonOverridden)
        return false;
    const QFileInfo fi(m_rustDaemonPath);
    return fi.exists() && fi.isExecutable();
}

bool UpdateStatus::ensureIpcRunning()
{
    if (!shouldUseRustIpc())
        return false;
    if (m_ipcProcess && m_ipcProcess->state() == QProcess::Running)
        return true;

    stopIpc();
    m_ipcProcess = new QProcess(this);
    m_ipcProcess->setProgram(m_rustDaemonPath);
    QStringList args = m_rustDaemonArgs;
    args.append(QStringLiteral("serve"));
    m_ipcProcess->setArguments(args);
    m_ipcProcess->setProcessChannelMode(QProcess::SeparateChannels);

    connect(m_ipcProcess, &QProcess::readyReadStandardOutput, this, &UpdateStatus::onIpcStdout);
    connect(m_ipcProcess, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        if (m_checkRequested && !m_activeCheckId.isEmpty()) {
            m_activeCheckId.clear();
            endCheck(QStringLiteral("failed"));
        }
        m_activeApplyId.clear();
        m_activeRepairId.clear();
        if (m_ipcProcess) {
            m_ipcProcess->deleteLater();
            m_ipcProcess = nullptr;
        }
    });
    connect(m_ipcProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart && m_ipcProcess) {
            m_ipcProcess->deleteLater();
            m_ipcProcess = nullptr;
        }
    });

    m_ipcProcess->start();
    if (!m_ipcProcess->waitForStarted(3000)) {
        stopIpc();
        return false;
    }
    return true;
}

bool UpdateStatus::sendIpcRequest(const QString &cmd, const QJsonObject &extra)
{
    if (!ensureIpcRunning() || !m_ipcProcess)
        return false;

    const QString id = QString::number(m_ipcNextId++);
    QJsonObject req = extra;
    req.insert(QStringLiteral("id"), id);
    req.insert(QStringLiteral("cmd"), cmd);

    if (cmd == QLatin1String("check"))
        m_activeCheckId = id;
    else if (cmd == QLatin1String("apply"))
        m_activeApplyId = id;
    else if (cmd == QLatin1String("repair"))
        m_activeRepairId = id;

    QByteArray line = QJsonDocument(req).toJson(QJsonDocument::Compact);
    line.append('\n');
    const qint64 written = m_ipcProcess->write(line);
    if (written != line.size()) {
        stopIpc();
        return false;
    }
    return true;
}

void UpdateStatus::onIpcStdout()
{
    if (!m_ipcProcess)
        return;
    m_ipcBuffer.append(m_ipcProcess->readAllStandardOutput());
    int nl = -1;
    while ((nl = m_ipcBuffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_ipcBuffer.left(nl).trimmed();
        m_ipcBuffer.remove(0, nl + 1);
        if (!line.isEmpty())
            handleIpcLine(line);
    }
}

void UpdateStatus::handleIpcLine(const QByteArray &line)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return;

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("event")) {
        handleIpcEvent(obj.value(QStringLiteral("event")).toObject());
    } else if (type == QLatin1String("response")) {
        handleIpcResponse(obj.value(QStringLiteral("id")).toString(), obj);
    }
}

void UpdateStatus::handleIpcEvent(const QJsonObject &event)
{
    const QString kind = event.value(QStringLiteral("kind")).toString();
    if (kind == QLatin1String("phase")) {
        const QString phase = event.value(QStringLiteral("phase")).toString();
        const int pct = qBound(0, event.value(QStringLiteral("percent")).toInt(), 100);
        const QString msg = event.value(QStringLiteral("message")).toString();
        if (!phase.isEmpty())
            m_phase = phase;
        if (m_phase == QLatin1String("checking")) {
            m_sawChecking = true;
            m_checkPercent = pct;
        } else if (m_phase == QLatin1String("installing")) {
            m_installPercent = pct;
        }
        m_liveProgressMessage = msg;
        Q_EMIT changed();
    } else if (kind == QLatin1String("package")) {
        const QString name = event.value(QStringLiteral("name")).toString();
        const QString pkgState = event.value(QStringLiteral("state")).toString();
        const int pct = qBound(0, event.value(QStringLiteral("percent")).toInt(), 100);
        m_installPercent = pct;
        m_liveProgressMessage = QStringLiteral("%1: %2").arg(name, pkgState);
        for (int i = 0; i < m_pending.size(); ++i) {
            QVariantMap entry = m_pending.at(i).toMap();
            if (entry.value(QStringLiteral("name")).toString() == name) {
                entry.insert(QStringLiteral("state"), pkgState);
                m_pending[i] = entry;
                break;
            }
        }
        Q_EMIT changed();
    } else if (kind == QLatin1String("snapshot")) {
        m_lastSnapshot = event.toVariantMap();
        Q_EMIT changed();
    } else if (kind == QLatin1String("waiting_for_lock")) {
        const QString msg = event.value(QStringLiteral("message")).toString();
        m_waitReason = QStringLiteral("busy");
        m_liveProgressMessage = msg.isEmpty()
            ? QStringLiteral("Waiting for package manager lock to clear…")
            : msg;
        Q_EMIT changed();
    } else if (kind == QLatin1String("warning")) {
        m_liveProgressMessage = event.value(QStringLiteral("message")).toString();
        Q_EMIT changed();
    }
}

void UpdateStatus::handleIpcResponse(const QString &id, const QJsonObject &msg)
{
    const QString status = msg.value(QStringLiteral("status")).toString();
    if (status == QLatin1String("ok")) {
        const QJsonObject data = msg.value(QStringLiteral("data")).toObject();
        if (data.contains(QStringLiteral("state")) && data.value(QStringLiteral("state")).isObject()) {
            applyStateObject(data.value(QStringLiteral("state")).toObject());
        } else if (data.contains(QStringLiteral("phase"))) {
            applyStateObject(data);
        }
        if (data.contains(QStringLiteral("flatpakPending"))) {
            m_flatpakPending = data.value(QStringLiteral("flatpakPending")).toArray().toVariantList();
        }
        if (data.contains(QStringLiteral("snapshot")) && data.value(QStringLiteral("snapshot")).isObject()) {
            m_lastSnapshot = data.value(QStringLiteral("snapshot")).toObject().toVariantMap();
        }
        if (!id.isEmpty() && id == m_activeCheckId) {
            m_activeCheckId.clear();
            endCheck(QString());
        } else {
            Q_EMIT changed();
        }
        if (!id.isEmpty() && id == m_activeApplyId)
            m_activeApplyId.clear();
        if (!id.isEmpty() && id == m_activeRepairId)
            m_activeRepairId.clear();
        return;
    }

    if (status == QLatin1String("error")) {
        const QJsonObject err = msg.value(QStringLiteral("error")).toObject();
        m_errorCode = err.value(QStringLiteral("code")).toString();
        m_errorDetail = err.value(QStringLiteral("message")).toString();
        m_liveProgressMessage = m_errorDetail;
        if (!id.isEmpty() && id == m_activeCheckId) {
            m_activeCheckId.clear();
            endCheck(QStringLiteral("failed"));
        } else {
            Q_EMIT changed();
        }
        if (!id.isEmpty() && id == m_activeApplyId)
            m_activeApplyId.clear();
        if (!id.isEmpty() && id == m_activeRepairId)
            m_activeRepairId.clear();
    }
}

void UpdateStatus::stopIpc()
{
    if (!m_ipcProcess)
        return;
    m_ipcProcess->disconnect(this);
    if (m_ipcProcess->state() != QProcess::NotRunning) {
        m_ipcProcess->closeWriteChannel();
        if (!m_ipcProcess->waitForFinished(1000)) {
            m_ipcProcess->terminate();
            if (!m_ipcProcess->waitForFinished(500))
                m_ipcProcess->kill();
        }
    }
    m_ipcProcess->deleteLater();
    m_ipcProcess = nullptr;
    m_ipcBuffer.clear();
}

// The folder of the state file. A fresh 1.0 Beta had no /var/lib/raye-update
// until the first check wrote it: a watch on a folder that does not exist
// fails without a word, and the page stayed on "Check for updates" while
// the check ran. Until it exists, the nearest folder above is watched.
void UpdateStatus::watchStateFolder()
{
    QString folder = QFileInfo(m_path).absolutePath();
    while (!QFileInfo(folder).isDir()) {
        const QString up = QFileInfo(folder).absolutePath();
        if (up == folder)
            break;
        folder = up;
    }
    if (folder == m_watchedFolder)
        return;
    if (!m_watchedFolder.isEmpty() && m_watchedFolder != QFileInfo(m_rebootRequiredPath).absolutePath())
        m_watcher.removePath(m_watchedFolder);
    m_watchedFolder = folder;
    m_watcher.addPath(folder);
}

void UpdateStatus::checkRebootRequired()
{
    const bool required = QFile::exists(m_rebootRequiredPath);
    if (required == m_rebootRequired)
        return;
    m_rebootRequired = required;
    Q_EMIT changed();
}

void UpdateStatus::applyStateObject(const QJsonObject &o)
{
    const QString phaseFromObj = o.value(QStringLiteral("phase")).toString();
    const QString v1State = o.value(QStringLiteral("state")).toString(phaseFromObj.isEmpty() ? QStringLiteral("idle") : phaseFromObj);
    m_state = v1State;
    m_phase = phaseFromObj.isEmpty() ? m_state : phaseFromObj;
    m_pending = o.value(QStringLiteral("pending")).toArray().toVariantList();
    m_storeApps = o.value(QStringLiteral("storeApps")).toArray().toVariantList();
    m_count = o.contains(QStringLiteral("count"))
        ? o.value(QStringLiteral("count")).toInt()
        : o.value(QStringLiteral("updates")).toInt(m_pending.size());
    m_reason = o.value(QStringLiteral("reason")).toString();
    m_waitReason = o.value(QStringLiteral("waitReason")).toString();
    m_checked = o.contains(QStringLiteral("lastCheck"))
        ? qint64(o.value(QStringLiteral("lastCheck")).toDouble())
        : qint64(o.value(QStringLiteral("checked")).toDouble());
    m_pausedUntil = o.contains(QStringLiteral("pausedUntil"))
        ? qint64(o.value(QStringLiteral("pausedUntil")).toDouble())
        : qint64(o.value(QStringLiteral("paused_until")).toDouble());
    m_packages.clear();
    if (o.contains(QStringLiteral("packages"))) {
        for (const QJsonValue &v : o.value(QStringLiteral("packages")).toArray())
            m_packages.append(v.toString());
    } else {
        for (const QVariant &v : m_pending)
            m_packages.append(v.toMap().value(QStringLiteral("name")).toString());
    }
    // a file without the key had every downloaded set wait for a restart
    m_needsRestart = o.value(QStringLiteral("needsRestart")).toBool(m_state == QLatin1String("ready"));
    m_readyId = o.value(QStringLiteral("readyId")).toString();
    m_installPercent = qBound(0, o.value(QStringLiteral("installPercent")).toInt(), 100);
    m_downloadedBytes = qint64(o.value(QStringLiteral("downloadedBytes")).toDouble());
    m_totalBytes = qint64(o.value(QStringLiteral("totalBytes")).toDouble());
    m_checkPercent = qBound(0, o.value(QStringLiteral("checkPercent")).toInt(), 100);
    m_bytesPerSecond = std::max<qint64>(0, qint64(o.value(QStringLiteral("bytesPerSecond")).toDouble()));
    m_secondsLeft = std::max<qint64>(0, qint64(o.value(QStringLiteral("secondsLeft")).toDouble()));
    m_firmware = o.value(QStringLiteral("firmware")).toArray().toVariantList();
    m_lastInstall = o.value(QStringLiteral("lastInstall")).toObject().toVariantMap();
    m_installedPackages.clear();
    for (const QJsonValue &v : o.value(QStringLiteral("lastInstall")).toObject().value(QStringLiteral("packages")).toArray())
        m_installedPackages.append(v.toString());
    m_errorCode = o.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString();
    m_errorDetail = o.value(QStringLiteral("error")).toObject().value(QStringLiteral("detail")).toString();
    m_armedThen = o.value(QStringLiteral("armed")).toObject().value(QStringLiteral("then")).toString();
    m_armedAfterInstall = o.value(QStringLiteral("armed")).toObject().value(QStringLiteral("afterInstall")).toBool();
    m_checkedEverything = o.value(QStringLiteral("checkedEverything")).toBool(true);
    m_brokenSources = o.value(QStringLiteral("brokenSources")).toArray().toVariantList();
    const QJsonObject hours = o.value(QStringLiteral("activeHours")).toObject();
    m_activeStart = hours.value(QStringLiteral("start")).toInt(8);
    m_activeEnd = hours.value(QStringLiteral("end")).toInt(17);
    m_autoRestart = o.value(QStringLiteral("autoRestart")).toBool();
}

// A check or a download the last restart cut leaves its phase in the file,
// and nothing runs any more: what is downloaded stands, as raye-update reads
// it at its next look.
void UpdateStatus::endCutRun(qint64 written)
{
    if (written >= m_startedAt || (m_phase != QLatin1String("checking") && m_phase != QLatin1String("downloading")))
        return;
    const bool ready = !m_readyId.isEmpty();
    m_phase = ready ? QStringLiteral("ready") : QStringLiteral("idle");
    m_state = ready && m_needsRestart ? QStringLiteral("ready") : QStringLiteral("idle");
    m_checkPercent = 0;
}

void UpdateStatus::reload()
{
    reloadChannel();   // a check follows every change of channel
    QFile f(m_path);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        applyStateObject(o);
        endCutRun(QFileInfo(f).lastModified().toSecsSinceEpoch());
        if (!m_watcher.files().contains(m_path))
            m_watcher.addPath(m_path);
    }
    m_rebootRequired = QFile::exists(m_rebootRequiredPath);
    followCheck();
    Q_EMIT changed();
    // an install that just ended has written to apt's log
    const qint64 stamp = qint64(m_lastInstall.value(QStringLiteral("time")).toDouble());
    if (stamp != m_historyStamp) {
        m_historyStamp = stamp;
        if (m_historyLoaded)
            reloadHistory();
    }
}

QVariantList UpdateStatus::history()
{
    if (!m_historyLoaded)
        reloadHistory();
    return m_history;
}

void UpdateStatus::reloadHistory()
{
    m_historyLoaded = true;
    QFile f(m_historyPath);
    m_history = f.open(QIODevice::ReadOnly) ? parseAptHistory(f.readAll()) : QVariantList();
    // firmware is not in apt's log: the last install says how many devices
    const int devices = m_lastInstall.value(QStringLiteral("firmware")).toInt();
    if (devices > 0) {
        const qint64 when = qint64(m_lastInstall.value(QStringLiteral("time")).toDouble());
        QVariantMap entry{{QStringLiteral("time"), when},
                          {QStringLiteral("firmware"), devices},
                          {QStringLiteral("packages"), QVariantList()}};
        auto at = std::find_if(m_history.begin(), m_history.end(), [when](const QVariant &e) {
            return e.toMap().value(QStringLiteral("time")).toLongLong() <= when;
        });
        m_history.insert(at, entry);
    }
    Q_EMIT historyChanged();
}

void UpdateStatus::setHistoryPath(const QString &path)
{
    m_historyPath = path;
    if (m_historyLoaded)
        reloadHistory();
}

QString UpdateStatus::kindOf(const QString &package)
{
    // raye-kernel only points at a kernel: it is not one of its own
    static const QRegularExpression kernel(QStringLiteral("^linux-(image|modules|headers|generic|signed|raye)"));
    static const QRegularExpression driver(
        QStringLiteral("^(nvidia-|libnvidia-|linux-firmware|firmware-|intel-microcode|amd64-microcode)"));
    const QString base = package.section(QLatin1Char(':'), 0, 0);
    if (kernel.match(base).hasMatch())
        return QStringLiteral("kernel");
    if (driver.match(base).hasMatch())
        return QStringLiteral("driver");
    return QStringLiteral("system");
}

QVariantList UpdateStatus::parseAptHistory(const QByteArray &log, int limit)
{
    // "Upgrade: firefox:amd64 (140.0, 141.0), libfoo:amd64 (1.0, 1.1)"
    static const QRegularExpression item(QStringLiteral("([^\\s,(]+) \\(([^,)]*)(?:, ([^)]*))?\\)"));
    QVariantList entries;
    qint64 time = 0;
    QVariantList packages;
    const auto close = [&] {
        if (!packages.isEmpty())
            entries.prepend(QVariantMap{{QStringLiteral("time"), time}, {QStringLiteral("packages"), packages}});
        packages.clear();
    };
    for (const QByteArray &raw : log.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        if (line.startsWith(QLatin1String("Start-Date: "))) {
            close();
            const QDateTime when = QDateTime::fromString(line.mid(12).simplified(), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            time = when.isValid() ? when.toSecsSinceEpoch() : 0;
        } else if (line.startsWith(QLatin1String("Upgrade: "))) {
            auto it = item.globalMatch(line.mid(9));
            while (it.hasNext()) {
                const auto m = it.next();
                const QString name = m.captured(1).section(QLatin1Char(':'), 0, 0);
                packages.append(QVariantMap{{QStringLiteral("name"), name},
                                            {QStringLiteral("from"), m.captured(2).trimmed()},
                                            {QStringLiteral("to"), m.captured(3).trimmed()},
                                            {QStringLiteral("kind"), kindOf(name)}});
            }
        }
    }
    close();
    if (entries.size() > limit)
        entries.erase(entries.begin() + limit, entries.end());
    return entries;
}

void UpdateStatus::checkNow()
{
    if (m_checkRequested)
        return;                 // one press is enough: the check is coming
    m_checkRequested = true;
    m_sawChecking = false;
    m_checkProblem.clear();
    m_requestedAt = QDateTime::currentSecsSinceEpoch();
    m_checkPoll.start();
    m_checkStart.start(m_checkStartTimeout);
    Q_EMIT changed();

    // Prefer Raye 3.0 NDJSON IPC (`raye-update-rs serve`) when available;
    // fall back transparently to legacy `raye-update check-now`.
    if (sendIpcRequest(QStringLiteral("check"),
                       {{QStringLiteral("includeFlatpak"), true},
                        {QStringLiteral("includeFirmware"), true},
                        {QStringLiteral("userRequested"), true}})) {
        return;
    }

    // through pkexec like the rest: no password for the people who run this
    // computer, and anyone else may take their time to type one. Started
    // as a child, not detached, so a refusal comes back to the page.
    auto *p = new QProcess(this);
    p->setProgram(m_toolPath);
    p->setArguments({QStringLiteral("check-now")});
    p->setProcessChannelMode(QProcess::ForwardedChannels);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        if (!m_checkRequested)
            return;
        if (status != QProcess::NormalExit)
            endCheck(QStringLiteral("failed"));
        else if (code == 126 || code == 127)
            endCheck(QStringLiteral("cancelled"));
        else if (code != 0)
            endCheck(QStringLiteral("failed"));
        else
            reload();           // the check may already be under way
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        p->deleteLater();
        if (m_checkRequested)
            endCheck(QStringLiteral("failed"));
    });
    p->start();
}

// A press is answered once the state file shows a check that ran for it:
// "checking" was seen, or a check time from after the press, and the
// phase moved on (the result, an error, a download that follows).
void UpdateStatus::followCheck()
{
    if (!m_checkRequested)
        return;
    if (m_phase == QLatin1String("checking")) {
        m_sawChecking = true;
        return;
    }
    if (m_sawChecking || (m_checked > 0 && m_checked >= m_requestedAt))
        endCheck(QString());
}

void UpdateStatus::endCheck(const QString &problem)
{
    m_checkRequested = false;
    m_sawChecking = false;
    m_checkProblem = problem;
    m_checkPoll.stop();
    m_checkStart.stop();
    Q_EMIT changed();
}

void UpdateStatus::installNow()
{
    if (sendIpcRequest(QStringLiteral("apply"),
                       {{QStringLiteral("mode"), QStringLiteral("live")},
                        {QStringLiteral("includeFlatpak"), false},
                        {QStringLiteral("userRequested"), true}})) {
        return;
    }
    // the install runs in a unit of its own: closing Settings or signing out
    // never cuts dpkg
    runTool({QStringLiteral("install-now")});
}

void UpdateStatus::installNowWithFlatpak()
{
    if (sendIpcRequest(QStringLiteral("apply"),
                       {{QStringLiteral("mode"), QStringLiteral("live")},
                        {QStringLiteral("includeFlatpak"), true},
                        {QStringLiteral("userRequested"), true}})) {
        return;
    }
    runTool({QStringLiteral("install-now")});
}

void UpdateStatus::repair()
{
    if (sendIpcRequest(QStringLiteral("repair")))
        return;
    runTool({QStringLiteral("check-now")});
}

void UpdateStatus::setRebootRequiredPath(const QString &path)
{
    const QString stateDir = QFileInfo(m_path).absolutePath();
    const QString oldDir = QFileInfo(m_rebootRequiredPath).absolutePath();
    if (oldDir != stateDir)
        m_watcher.removePath(oldDir);
    m_rebootRequiredPath = path;
    m_watcher.addPath(QFileInfo(path).absolutePath());
    reload();
}
void UpdateStatus::restartAndInstall()
{
    if (m_restarting)
        return;
    m_restarting = true;
    Q_EMIT restartingChanged();
    reload();
    // the timer's check may have begun behind the question: the set is still
    // on the disk
    const bool looking = m_phase == QLatin1String("checking") || m_phase == QLatin1String("waiting");
    const bool downloaded = m_state == QLatin1String("ready") || (looking && m_needsRestart && !m_readyId.isEmpty());
    if (!downloaded) {
        if (m_phase == QLatin1String("downloading") && m_count > 0 && !m_rebootRequired) {
            // the updates are not all there: a restart would install none
            finish(QStringLiteral("failed"));
            return;
        }
        // nothing downloaded to set up: a plain restart
        restart();
        return;
    }
    // arm the downloaded set (the program goes through pkexec), then restart
    auto *p = new QProcess(this);
    p->setProgram(m_toolPath);
    p->setArguments({QStringLiteral("arm"), QStringLiteral("--then"), QStringLiteral("restart")});
    p->setProcessChannelMode(QProcess::ForwardedChannels);
    connect(p, &QProcess::finished, this, [this, p, looking](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        if (status != QProcess::NormalExit) {
            finish(QStringLiteral("failed"));
            return;
        }
        switch (code) {
        case 3: // nothing downloaded after all: the restart is still wanted
            if (looking) {  // a raye-update before 3.1 refuses during its own check
                finish(QStringLiteral("failed"));
                return;
            }
            restart();
            return;
        case 0: // armed
        case 4: // another tool already set an install up for the next start
            restart();
            return;
        case 126: // pkexec: no password given
        case 127:
            finish(QStringLiteral("cancelled"));
            return;
        default:
            finish(QStringLiteral("failed"));
        }
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        p->deleteLater();
        finish(QStringLiteral("failed"));
    });
    p->start();
}

void UpdateStatus::restart()
{
    QPointer<UpdateStatus> self(this);
    m_restart([self](bool ok) {
        if (self)
            self->finish(ok ? QString() : QStringLiteral("restart"));
    });
}

void UpdateStatus::finish(const QString &failure)
{
    // on success the session is going away: stay "restarting" until then,
    // unless an app that would not close kept it
    if (failure.isEmpty()) {
        QTimer::singleShot(RestartGrace, this, [this] {
            m_restarting = false;
            Q_EMIT restartingChanged();
        });
        return;
    }
    m_restarting = false;
    Q_EMIT restartingChanged();
    Q_EMIT restartFailed(failure);
}

// raye-update runs these through pkexec, allowed without a password for
// the people who run this computer (polkit rule shipped with raye-update).
// The state file changes when they are done, and the page follows it.
void UpdateStatus::runTool(const QStringList &arguments)
{
    QProcess::startDetached(m_toolPath, arguments);
}

void UpdateStatus::pause(int weeks)
{
    if (weeks < 1 || weeks > 5)
        return;
    runTool({QStringLiteral("pause"), QString::number(weeks)});
}

void UpdateStatus::resume()
{
    runTool({QStringLiteral("resume")});
}

void UpdateStatus::cancelInstall()
{
    runTool({QStringLiteral("disarm")});
}

bool UpdateStatus::validActiveHours(int start, int end)
{
    if (start < 0 || start > 23 || end < 0 || end > 23 || start == end)
        return false;
    return (end - start + 24) % 24 <= 18;
}

void UpdateStatus::setActiveHours(int start, int end)
{
    if (!validActiveHours(start, end))
        return;
    runTool({QStringLiteral("active-hours"), QString::number(start), QString::number(end)});
}

void UpdateStatus::setAutoRestart(bool on)
{
    runTool({QStringLiteral("auto-restart"), on ? QStringLiteral("on") : QStringLiteral("off")});
}

// Raye Insider (raye-update docs/insider.md): no file is Stable; the file
// raye-update writes lists the channel suite first.
QString UpdateStatus::channelOfSource(const QByteArray &text)
{
    static const QHash<QString, QString> suites = {
        {QStringLiteral("resolute-public-beta"), QStringLiteral("public-beta")},
        {QStringLiteral("resolute-beta"), QStringLiteral("beta")},
        {QStringLiteral("resolute-dev"), QStringLiteral("dev")},
    };
    for (const QByteArray &raw : text.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(QLatin1Char('#')))
            continue;
        if (line.section(QLatin1Char(':'), 0, 0).trimmed().compare(QLatin1String("Suites"), Qt::CaseInsensitive) == 0) {
            const QString firstSuite = line.section(QLatin1Char(':'), 1).simplified().section(QLatin1Char(' '), 0, 0);
            return suites.value(firstSuite, QStringLiteral("unknown"));
        }
    }
    return QStringLiteral("unknown");
}

void UpdateStatus::reloadChannel()
{
    QFile f(m_insiderPath);
    const QString channel = f.open(QIODevice::ReadOnly) ? channelOfSource(f.readAll()) : QStringLiteral("stable");
    if (channel != m_channel) {
        m_channel = channel;
        Q_EMIT channelChanged();
    }
}

void UpdateStatus::setChannel(const QString &channel)
{
    static const QStringList known = {QStringLiteral("stable"), QStringLiteral("public-beta"),
                                      QStringLiteral("beta"), QStringLiteral("dev")};
    if (!known.contains(channel) || m_channelBusy || channel == m_channel)
        return;
    m_channelBusy = true;
    Q_EMIT channelChanged();
    auto *p = new QProcess(this);
    p->setProgram(m_toolPath);
    p->setArguments({QStringLiteral("channel"), QStringLiteral("set"), channel});
    p->setProcessChannelMode(QProcess::ForwardedChannels);
    auto done = [this, p](const QString &failure) {
        p->deleteLater();
        m_channelBusy = false;
        reloadChannel();
        Q_EMIT channelChanged();
        if (!failure.isEmpty())
            Q_EMIT channelFailed(failure);
    };
    connect(p, &QProcess::finished, this, [done](int code, QProcess::ExitStatus status) {
        // pkexec: 126 the password was not given, 127 not allowed
        done(status != QProcess::NormalExit ? QStringLiteral("failed")
             : (code == 126 || code == 127) ? QStringLiteral("cancelled")
             : code != 0 ? QStringLiteral("failed") : QString());
    });
    connect(p, &QProcess::errorOccurred, this, [done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done(QStringLiteral("failed"));
    });
    p->start();
}
