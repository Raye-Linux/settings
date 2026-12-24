// SPDX-License-Identifier: GPL-3.0-or-later
#include "accentcolors.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDebug>
#include <QImageReader>
#include <QPointer>
#include <QRegularExpression>
#include <QThreadPool>

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
const QString kwinService = QStringLiteral("org.kde.KWin");
// the window backgrounds of Raye Night and Raye Day, and their text colours
const QColor nightWindow(0x14, 0x13, 0x18);
const QColor dayWindow(0xf5, 0xf4, 0xf7);
const QColor lightText(0xff, 0xff, 0xff);
const QColor darkText(0x17, 0x15, 0x1c);
constexpr double seen = 2.5; // a filled button against its window

// KWin answers with the number inside a structure, (u)
QColor colorOf(const QVariant &answer)
{
    if (answer.metaType() == QMetaType::fromType<uint>())
        return QColor(QRgb(answer.toUInt())).toRgb();
    if (answer.metaType() != QMetaType::fromType<QDBusArgument>())
        return {};
    const auto argument = answer.value<QDBusArgument>();
    if (argument.currentSignature() != QLatin1String("(u)"))
        return {};
    uint rgb = 0;
    argument.beginStructure();
    argument >> rgb;
    argument.endStructure();
    return QColor(QRgb(rgb)).toRgb();
}

KConfigGroup recentGroup()
{
    return KSharedConfig::openConfig(QStringLiteral("raye-settingsrc"))->group(QStringLiteral("Colors"));
}

double luminance(const QColor &c)
{
    const auto lin = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}

bool alike(const QColor &a, const QColor &b)
{
    return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) < 60;
}
}

AccentColors::AccentColors(QObject *parent)
    : QObject(parent)
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    m_canPick = bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(kwinService).value();
}

double AccentColors::contrast(const QColor &a, const QColor &b)
{
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

bool AccentColors::hardToSee(const QColor &color, bool night)
{
    return contrast(color, night ? nightWindow : dayWindow) < seen;
}

QColor AccentColors::readable(const QColor &color, bool night)
{
    const QColor toward = night ? lightText : darkText;
    for (int step = 0; step <= 50; ++step) {
        const double t = step / 50.0;
        const auto mix = [t](int from, int to) { return int(std::lround(from + (to - from) * t)); };
        const QColor c(mix(color.red(), toward.red()), mix(color.green(), toward.green()), mix(color.blue(), toward.blue()));
        if (!hardToSee(c, night))
            return c;
    }
    return color;
}

QColor AccentColors::fromText(const QString &text)
{
    static const QRegularExpression shape(QStringLiteral("\\A#?([0-9a-fA-F]{6}|[0-9a-fA-F]{3})\\z"));
    const QRegularExpressionMatch match = shape.match(text.trimmed());
    return match.hasMatch() ? QColor(QLatin1Char('#') + match.captured(1)) : QColor();
}

// --- the colours of the background picture ---------------------------------

QList<QColor> AccentColors::colorsOf(const QImage &picture, int most)
{
    if (picture.isNull())
        return {};
    const QImage small = picture.scaled(96, 96, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    struct Bin {
        double weight = 0, r = 0, g = 0, b = 0;
    };
    // hues in steps of 15 degrees; greys do not make an accent
    std::array<Bin, 24> bins;
    for (int y = 0; y < small.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(small.constScanLine(y));
        for (int x = 0; x < small.width(); ++x) {
            const QColor c(line[x]);
            const double s = c.hsvSaturationF(), v = c.valueF();
            if (s < 0.2 || v < 0.15)
                continue;
            const double weight = s * s * v;
            Bin &bin = bins[size_t(qBound(0, int(c.hsvHueF() * 24), 23))];
            bin.weight += weight;
            bin.r += c.redF() * weight;
            bin.g += c.greenF() * weight;
            bin.b += c.blueF() * weight;
        }
    }
    std::sort(bins.begin(), bins.end(), [](const Bin &a, const Bin &b) { return a.weight > b.weight; });
    QList<QColor> colors;
    for (const Bin &bin : bins) {
        // less than a few pixels is noise
        if (colors.size() >= most || bin.weight < 3)
            break;
        QColor c = QColor::fromRgbF(float(bin.r / bin.weight), float(bin.g / bin.weight), float(bin.b / bin.weight));
        // an average is dull: a little stronger, and bright enough for a button
        c = QColor::fromHsvF(c.hsvHueF(), qMin(1.0f, c.hsvSaturationF() * 1.15f), qBound(0.55f, c.valueF(), 0.92f)).toRgb();
        if (std::none_of(colors.cbegin(), colors.cend(), [&c](const QColor &other) { return alike(c, other); }))
            colors << c;
    }
    return colors;
}

void AccentColors::setPicture(const QUrl &picture)
{
    if (picture == m_picture)
        return;
    m_picture = picture;
    Q_EMIT pictureChanged();
    if (!picture.isLocalFile()) {
        if (!m_pictureColors.isEmpty()) {
            m_pictureColors.clear();
            Q_EMIT pictureColorsChanged();
        }
        return;
    }
    // a 4K picture takes a moment: the page never waits for it
    QThreadPool::globalInstance()->start([self = QPointer<AccentColors>(this), app = QPointer<QObject>(qApp), picture] {
        QImageReader reader(picture.toLocalFile());
        const QSize size = reader.size();
        if (size.isValid() && qMax(size.width(), size.height()) > 256)
            reader.setScaledSize(size.scaled(256, 256, Qt::KeepAspectRatio));
        QVariantList found;
        const QList<QColor> colors = colorsOf(reader.read());
        for (const QColor &c : colors)
            found << c;
        if (!app)
            return;
        QMetaObject::invokeMethod(app, [self, picture, found] {
            // the page is closed, or shows another picture by now
            if (!self || self->m_picture != picture || self->m_pictureColors == found)
                return;
            self->m_pictureColors = found;
            Q_EMIT self->pictureColorsChanged();
        }, Qt::QueuedConnection);
    });
}

// --- the last colours used ---------------------------------------------------

QVariantList AccentColors::recent() const
{
    QVariantList list;
    const QStringList kept = recentGroup().readEntry("RecentAccents", QStringList());
    for (const QString &text : kept) {
        const QColor c = fromText(text);
        if (c.isValid() && list.size() < recentKept)
            list << c;
    }
    return list;
}

void AccentColors::addRecent(const QColor &color)
{
    if (!color.isValid())
        return;
    KConfigGroup g = recentGroup();
    QStringList list = g.readEntry("RecentAccents", QStringList());
    const QString name = color.name(QColor::HexRgb);
    if (list.value(0) == name)
        return;
    list.removeAll(name);
    list.prepend(name);
    g.writeEntry("RecentAccents", QStringList(list.mid(0, recentKept)));
    g.sync();
    Q_EMIT recentChanged();
}

// --- a colour from the screen -------------------------------------------------

void AccentColors::pickFromScreen()
{
    if (m_picking || !m_canPick)
        return;
    m_picking = true;
    Q_EMIT pickingChanged();
    const QDBusMessage call = QDBusMessage::createMethodCall(kwinService, QStringLiteral("/ColorPicker"), QStringLiteral("org.kde.kwin.ColorPicker"),
                                                             QStringLiteral("pick"));
    // answered when the person clicks: two minutes to find the colour
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 120000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        m_picking = false;
        Q_EMIT pickingChanged();
        const QDBusMessage reply = w->reply();
        if (w->isError() && w->error().name().endsWith(QLatin1String(".Cancelled")))
            return;
        const QColor color = w->isError() ? QColor() : colorOf(reply.arguments().value(0));
        if (color.isValid()) {
            Q_EMIT picked(color);
            return;
        }
        qWarning() << "The window manager gave no color of the screen:" << w->error().message() << reply.signature();
        Q_EMIT pickFailed();
    });
}
