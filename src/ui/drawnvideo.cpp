// SPDX-License-Identifier: GPL-3.0-or-later

#include "drawnvideo.h"

#include <QPainter>
#include <QVideoFrame>

DrawnVideo::DrawnVideo(QQuickItem *parent)
    : QQuickPaintedItem(parent)
    , m_sink(new QVideoSink(this))
{
    connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        m_frame = isVisible() ? frame.toImage() : QImage();
        update();
    });
}

QVideoSink *DrawnVideo::videoSink() const
{
    return m_sink;
}

void DrawnVideo::paint(QPainter *painter)
{
    if (m_frame.isNull())
        return;
    QRectF target(QPointF(), QSizeF(m_frame.size()).scaled(size(), Qt::KeepAspectRatio));
    target.moveCenter(QRectF(QPointF(), size()).center());
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(target, m_frame);
}
