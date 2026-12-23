// SPDX-License-Identifier: GPL-3.0-or-later
#include "windowframes.h"

#include "multitasking.h"

#include <KConfigGroup>
#include <QDBusConnection>
#include <QDBusMessage>

#include <algorithm>

namespace {

const QString decoration = QStringLiteral("org.kde.kdecoration2");
const QString frames = QStringLiteral("Windeco");
const QColor closeRed(0xe5, 0x33, 0x4f);
const QColor rayeViolet(0x7b, 0x3c, 0xff);

// KWin's letters for the three caption buttons
const QList<std::pair<QChar, QString>> captionButtons{
    {QLatin1Char('I'), QStringLiteral("minimize")},
    {QLatin1Char('A'), QStringLiteral("maximize")},
    {QLatin1Char('X'), QStringLiteral("close")},
};

QString nameOf(QChar letter)
{
    for (const auto &[known, name] : captionButtons) {
        if (known == letter)
            return name;
    }
    return {};
}

// `letters` without the three caption buttons
QString others(const QString &letters)
{
    QString out;
    for (const QChar letter : letters) {
        if (nameOf(letter).isEmpty())
            out.append(letter);
    }
    return out;
}

// the ready sizes of a style; "medium" is the style's own
WindowFrames::Sizes readySizes(const QString &style, const QString &size)
{
    const bool small = size == QLatin1String("small");
    if (!small && size != QLatin1String("large"))
        return {};
    if (style == QLatin1String("round"))
        return small ? WindowFrames::Sizes{28, 22, 9, 28} : WindowFrames::Sizes{44, 34, 13, 40};
    if (style == QLatin1String("dots"))
        return small ? WindowFrames::Sizes{20, 12, 9, 28} : WindowFrames::Sizes{32, 20, 13, 40};
    if (style == QLatin1String("glass"))
        return small ? WindowFrames::Sizes{23, 16, 9, 28} : WindowFrames::Sizes{36, 25, 13, 38};
    return small ? WindowFrames::Sizes{38, 28, 9, 28} : WindowFrames::Sizes{58, 40, 13, 40};
}

QColor asColor(const QString &value)
{
    return value.size() == 7 && value.startsWith(QLatin1Char('#')) ? QColor::fromString(value) : QColor();
}

}

WindowFrames::WindowFrames(QObject *parent)
    : QObject(parent)
    , m_kwinrc(KSharedConfig::openConfig(QStringLiteral("kwinrc")))
    , m_rayerc(KSharedConfig::openConfig(QStringLiteral("rayerc")))
    , m_shellrc(KSharedConfig::openConfig(QStringLiteral("rayeshellrc")))
    , m_kwinWatcher(KConfigWatcher::create(m_kwinrc))
    , m_rayeWatcher(KConfigWatcher::create(m_rayerc))
    , m_shellWatcher(KConfigWatcher::create(m_shellrc))
{
    connect(m_shellWatcher.data(), &KConfigWatcher::configChanged, this, &WindowFrames::changed);
    connect(m_kwinWatcher.data(), &KConfigWatcher::configChanged, this, &WindowFrames::changed);
    connect(m_rayeWatcher.data(), &KConfigWatcher::configChanged, this, &WindowFrames::changed);
}

QStringList WindowFrames::orderIn(const QString &left, const QString &right)
{
    QStringList order;
    const QString both = left + right;
    for (const QChar letter : both) {
        const QString name = nameOf(letter);
        if (!name.isEmpty() && !order.contains(name))
            order.append(name);
    }
    // a button that was taken away: before Close, where people look for it
    for (const auto &[letter, name] : captionButtons) {
        if (!order.contains(name))
            order.insert(std::max(qsizetype(0), order.indexOf(QStringLiteral("close"))), name);
    }
    return order;
}

std::pair<QString, QString> WindowFrames::lettersFor(const QString &left, const QString &right, const QString &side, const QStringList &order)
{
    QString block;
    for (const QString &name : order) {
        for (const auto &[letter, known] : captionButtons) {
            if (known == name)
                block.append(letter);
        }
    }
    if (side == QLatin1String("left"))
        return {block + others(left), others(right)};
    return {others(left), others(right) + block};
}

QString WindowFrames::letters(const char *key) const
{
    const bool onRight = qstrcmp(key, "ButtonsOnRight") == 0;
    return m_kwinrc->group(decoration).readEntry(key, onRight ? QStringLiteral("IAX") : QString());
}

bool WindowFrames::rayeFrames() const
{
    // the shell's own file names this key since the decoration knows its new ones
    return m_kwinrc->group(decoration).readEntry("library", QStringLiteral("org.raye.decoration")) == QLatin1String("org.raye.decoration")
        && MultitaskingSettings::systemDefines(QStringLiteral("rayeshellrc"), QStringLiteral("Taskbar"), QStringLiteral("Order"));
}

QString WindowFrames::side() const
{
    return letters("ButtonsOnLeft").contains(QLatin1Char('X')) ? QStringLiteral("left") : QStringLiteral("right");
}

void WindowFrames::setSide(const QString &side)
{
    if ((side != QLatin1String("left") && side != QLatin1String("right")) || side == this->side())
        return;
    // Close stays at the corner of the window: the row turns round with it
    QStringList turned = order();
    std::reverse(turned.begin(), turned.end());
    writeButtons(side, turned);
}

QStringList WindowFrames::order() const
{
    return orderIn(letters("ButtonsOnLeft"), letters("ButtonsOnRight"));
}

void WindowFrames::setOrder(const QStringList &order)
{
    QStringList sorted = order;
    QStringList known = this->order();
    if (order == known)
        return;
    sorted.sort();
    known.sort();
    if (sorted == known)
        writeButtons(side(), order);
}

void WindowFrames::writeButtons(const QString &side, const QStringList &order)
{
    // a button that is taken away stays away
    const QStringList drawn = shownButtons();
    QStringList row;
    for (const QString &name : order) {
        if (drawn.contains(name))
            row.append(name);
    }
    writeRow(side, row);
}

void WindowFrames::writeRow(const QString &side, const QStringList &row)
{
    const auto [left, right] = lettersFor(letters("ButtonsOnLeft"), letters("ButtonsOnRight"), side, row);
    KConfigGroup g = m_kwinrc->group(decoration);
    g.writeEntry("ButtonsOnLeft", left, KConfig::Notify);
    g.writeEntry("ButtonsOnRight", right, KConfig::Notify);
    m_kwinrc->sync();
    applyNow();
}

QStringList WindowFrames::shownButtons() const
{
    const QString both = letters("ButtonsOnLeft") + letters("ButtonsOnRight");
    QStringList shown;
    const QStringList all = order();
    for (const QString &name : all) {
        for (const auto &[letter, known] : captionButtons) {
            if (known == name && (both.contains(letter) || name == QLatin1String("close")))
                shown.append(name);
        }
    }
    return shown;
}

void WindowFrames::showButton(const QString &name, bool shown)
{
    if (name != QLatin1String("minimize") && name != QLatin1String("maximize"))
        return;
    QStringList row = shownButtons();
    if (row.contains(name) == shown)
        return;
    if (!shown) {
        row.removeAll(name);
    } else {
        // back where order() has kept its place
        const QStringList all = order();
        QStringList with;
        for (const QString &known : all) {
            if (known == name || row.contains(known))
                with.append(known);
        }
        row = with;
    }
    writeRow(side(), row);
}

QString WindowFrames::buttonStyle() const
{
    const QString value = m_rayerc->group(frames).readEntry("ButtonStyle", QString());
    const QStringList styles{QStringLiteral("wide"), QStringLiteral("round"), QStringLiteral("dots"), QStringLiteral("glass")};
    return styles.contains(value) ? value : QStringLiteral("auto");
}

void WindowFrames::setButtonStyle(const QString &style)
{
    if (style == buttonStyle())
        return;
    // a ready size stays that size in the new style; sizes made for one style do not suit another
    const QString size = this->size();
    m_rayerc->group(frames).writeEntry("ButtonStyle", style, KConfig::Notify);
    writeSizes(readySizes(drawnStyle(), size));
}

bool WindowFrames::glassLook() const
{
    const QString look = m_shellrc->group(QStringLiteral("Appearance")).readEntry("Look", QString()).trimmed().toLower();
    return look == QLatin1String("windows7") || look == QLatin1String("win7") || look == QLatin1String("7");
}

QString WindowFrames::drawnStyle() const
{
    const QString style = buttonStyle();
    if (style != QLatin1String("auto"))
        return style;
    return glassLook() ? QStringLiteral("glass") : QStringLiteral("wide");
}

WindowFrames::Sizes WindowFrames::ownSizes(const QString &style, bool glassLook)
{
    const int bar = glassLook ? 30 : 32;
    if (style == QLatin1String("round"))
        return {34, 26, 10, bar};
    if (style == QLatin1String("dots"))
        return {24, 14, 10, bar};
    if (style == QLatin1String("glass"))
        return {27, 19, 10, bar};
    return {46, bar, 10, bar};
}

WindowFrames::Sizes WindowFrames::chosenSizes() const
{
    const KConfigGroup g = m_rayerc->group(frames);
    const auto read = [&g](const char *key, int largest) { return std::clamp(g.readEntry(key, 0), 0, largest); };
    return {read("ButtonWidth", 80), read("ButtonHeight", 48), read("SignSize", 20), read("TitleBarHeight", 56)};
}

void WindowFrames::writeSizes(const Sizes &sizes)
{
    KConfigGroup g = m_rayerc->group(frames);
    const auto write = [&g](const char *key, int value) {
        if (value > 0)
            g.writeEntry(key, value, KConfig::Notify);
        else
            g.revertToDefault(key, KConfig::Notify);
    };
    write("ButtonWidth", sizes.width);
    write("ButtonHeight", sizes.height);
    write("SignSize", sizes.sign);
    write("TitleBarHeight", sizes.bar);
    m_rayerc->sync();
    applyNow();
}

QString WindowFrames::size() const
{
    const Sizes chosen = chosenSizes();
    for (const QString &name : {QStringLiteral("medium"), QStringLiteral("small"), QStringLiteral("large")}) {
        if (chosen == readySizes(drawnStyle(), name))
            return name;
    }
    return QStringLiteral("custom");
}

void WindowFrames::setSize(const QString &size)
{
    if (size == this->size() || (size != QLatin1String("small") && size != QLatin1String("medium") && size != QLatin1String("large")))
        return;
    writeSizes(readySizes(drawnStyle(), size));
}

int WindowFrames::buttonWidth() const
{
    const int chosen = chosenSizes().width;
    return chosen > 0 ? chosen : ownSizes(drawnStyle(), glassLook()).width;
}

void WindowFrames::setButtonWidth(int width)
{
    Sizes sizes = chosenSizes();
    sizes.width = std::clamp(width, 16, 80);
    writeSizes(sizes);
}

int WindowFrames::buttonHeight() const
{
    const int chosen = chosenSizes().height;
    if (chosen > 0)
        return chosen;
    // the wide buttons are as tall as the bar
    return drawnStyle() == QLatin1String("wide") ? titleBarHeight() : ownSizes(drawnStyle(), glassLook()).height;
}

void WindowFrames::setButtonHeight(int height)
{
    Sizes sizes = chosenSizes();
    sizes.height = std::clamp(height, 10, 48);
    writeSizes(sizes);
}

int WindowFrames::signSize() const
{
    const int chosen = chosenSizes().sign;
    return chosen > 0 ? chosen : ownSizes(drawnStyle(), glassLook()).sign;
}

void WindowFrames::setSignSize(int size)
{
    Sizes sizes = chosenSizes();
    sizes.sign = std::clamp(size, 6, 20);
    writeSizes(sizes);
}

int WindowFrames::titleBarHeight() const
{
    const int chosen = chosenSizes().bar;
    return chosen > 0 ? chosen : ownSizes(drawnStyle(), glassLook()).bar;
}

void WindowFrames::setTitleBarHeight(int height)
{
    Sizes sizes = chosenSizes();
    sizes.bar = std::clamp(height, 24, 56);
    writeSizes(sizes);
}

bool WindowFrames::wideClose() const
{
    const QString value = m_rayerc->group(frames).readEntry("WideClose", QString());
    return value == QLatin1String("yes") || (value != QLatin1String("no") && drawnStyle() == QLatin1String("glass"));
}

void WindowFrames::setWideClose(bool wide)
{
    if (wide != wideClose())
        writeFrame("WideClose", wide ? QStringLiteral("yes") : QStringLiteral("no"));
}

bool WindowFrames::ownCloseColor() const
{
    return !asColor(m_rayerc->group(frames).readEntry("CloseColor", QString())).isValid();
}

void WindowFrames::setOwnCloseColor(bool own)
{
    if (own == ownCloseColor())
        return;
    if (!own) {
        setCloseColor(closeRed);
        return;
    }
    m_rayerc->group(frames).revertToDefault("CloseColor", KConfig::Notify);
    m_rayerc->sync();
    applyNow();
}

QColor WindowFrames::closeColor() const
{
    const QColor color = asColor(m_rayerc->group(frames).readEntry("CloseColor", QString()));
    return color.isValid() ? color : closeRed;
}

void WindowFrames::setCloseColor(const QColor &color)
{
    if (color.isValid())
        writeFrame("CloseColor", color.name(QColor::HexRgb));
}

void WindowFrames::reset()
{
    KConfigGroup buttons = m_kwinrc->group(decoration);
    for (const char *key : {"ButtonsOnLeft", "ButtonsOnRight"})
        buttons.revertToDefault(key, KConfig::Notify);
    m_kwinrc->sync();
    KConfigGroup g = m_rayerc->group(frames);
    for (const char *key : {"ButtonStyle", "ButtonWidth", "ButtonHeight", "SignSize", "TitleBarHeight", "WideClose", "CloseColor", "OutlineWidth", "OutlineColor",
                            "AccentBorder"})
        g.revertToDefault(key, KConfig::Notify);
    m_rayerc->sync();
    applyNow();
}

int WindowFrames::borderWidth() const
{
    return std::clamp(m_rayerc->group(frames).readEntry("OutlineWidth", 1), 0, widestBorder);
}

void WindowFrames::setBorderWidth(int width)
{
    width = std::clamp(width, 0, widestBorder);
    if (width != borderWidth())
        writeFrame("OutlineWidth", width);
}

QString WindowFrames::borderColorMode() const
{
    const KConfigGroup g = m_rayerc->group(frames);
    if (asColor(g.readEntry("OutlineColor", QString())).isValid())
        return QStringLiteral("custom");
    return g.readEntry("AccentBorder", false) ? QStringLiteral("accent") : QStringLiteral("auto");
}

void WindowFrames::setBorderColorMode(const QString &mode)
{
    if (mode == borderColorMode())
        return;
    if (mode == QLatin1String("custom")) {
        setBorderColor(borderColor());
        return;
    }
    KConfigGroup g = m_rayerc->group(frames);
    g.revertToDefault("OutlineColor", KConfig::Notify);
    writeFrame("AccentBorder", mode == QLatin1String("accent"));
}

QColor WindowFrames::borderColor() const
{
    const QColor color = asColor(m_rayerc->group(frames).readEntry("OutlineColor", QString()));
    return color.isValid() ? color : rayeViolet;
}

void WindowFrames::setBorderColor(const QColor &color)
{
    if (color.isValid())
        writeFrame("OutlineColor", color.name(QColor::HexRgb));
}

void WindowFrames::writeFrame(const char *key, const QVariant &value)
{
    m_rayerc->group(frames).writeEntry(key, value, KConfig::Notify);
    m_rayerc->sync();
    applyNow();
}

void WindowFrames::applyNow()
{
    // KWin and its decoration read their files again on this signal
    QDBusConnection::sessionBus().send(
        QDBusMessage::createSignal(QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reloadConfig")));
    Q_EMIT changed();
}
