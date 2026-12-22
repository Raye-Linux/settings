// SPDX-License-Identifier: GPL-3.0-or-later
// The picture of a camera when Qt draws without OpenGL, where VideoOutput
// stays black. CaptureSession.videoOutput takes it like a VideoOutput.

#pragma once

#include <QImage>
#include <QQmlEngine>
#include <QQuickPaintedItem>
#include <QVideoSink>

class DrawnVideo : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVideoSink *videoSink READ videoSink CONSTANT)

public:
    explicit DrawnVideo(QQuickItem *parent = nullptr);

    // Qt Multimedia calls it by name
    Q_INVOKABLE QVideoSink *videoSink() const;
    void paint(QPainter *painter) override;

private:
    QVideoSink *m_sink;
    QImage m_frame;
};
