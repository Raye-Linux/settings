// SPDX-License-Identifier: GPL-3.0-or-later

#include "graphicscard.h"

#include <QDir>
#include <QFile>
#include <QQuickWindow>

namespace GraphicsCard
{
bool present(const QString &sysfs)
{
    if (qEnvironmentVariableIntValue("LIBGL_ALWAYS_SOFTWARE") != 0)
        return false;
    const QDir drm(sysfs + QStringLiteral("/class/drm"));
    const QStringList nodes = drm.entryList({QStringLiteral("renderD*")}, QDir::Dirs | QDir::System);
    for (const QString &node : nodes) {
        const QDir device(drm.filePath(node + QStringLiteral("/device")));
        const QStringList virtio = device.entryList({QStringLiteral("virtio*")}, QDir::Dirs);
        if (virtio.isEmpty())
            return true;
        // the first feature bit of a virtio card is 3D (VIRTIO_GPU_F_VIRGL)
        QFile features(device.filePath(virtio.first() + QStringLiteral("/features")));
        if (!features.open(QIODevice::ReadOnly) || features.read(1) != "0")
            return true;
    }
    return false;
}

void chooseRenderer(bool card)
{
    if (!card && qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND") && qEnvironmentVariableIsEmpty("QSG_RHI_BACKEND"))
        QQuickWindow::setSceneGraphBackend(QStringLiteral("software"));
}
}
