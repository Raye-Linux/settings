// SPDX-License-Identifier: GPL-3.0-or-later
#include "vpnimportrequest.h"

#include <QFileInfo>
#include <QQmlEngine>
#include <QUrl>

VpnImportRequest::VpnImportRequest(QObject *parent)
    : QObject(parent)
{
}

VpnImportRequest *VpnImportRequest::instance()
{
    static VpnImportRequest *shared = new VpnImportRequest;
    return shared;
}

VpnImportRequest *VpnImportRequest::create(QQmlEngine *, QJSEngine *)
{
    QQmlEngine::setObjectOwnership(instance(), QQmlEngine::CppOwnership);
    return instance();
}

QString VpnImportRequest::localFile(const QString &what)
{
    QString path = what.trimmed();
    if (path.isEmpty())
        return {};
    if (path.contains(QLatin1String("://"))) {
        const QUrl url(path);
        if (!url.isLocalFile())
            return {};
        path = url.toLocalFile();
    }
    const QFileInfo info(path);
    if (!info.isFile() || !info.isReadable())
        return {};
    return info.absoluteFilePath();
}

bool VpnImportRequest::request(const QString &what)
{
    const QString path = localFile(what);
    if (path.isEmpty())
        return false;
    m_pending = path;
    Q_EMIT pendingChanged();
    return true;
}

QString VpnImportRequest::take()
{
    const QString path = m_pending;
    if (!path.isEmpty()) {
        m_pending.clear();
        Q_EMIT pendingChanged();
    }
    return path;
}
