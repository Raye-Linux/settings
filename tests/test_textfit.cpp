// SPDX-License-Identifier: GPL-3.0-or-later
// German, Russian, Hungarian and Ukrainian words are long: in a narrow window no text of these
// pages leaves the window, is squeezed to nothing or is cut short.
#include <QFontMetricsF>
#include <QRegularExpression>
#include <KLocalizedContext>
#include <KLocalizedString>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QTest>

#include <clocale>

namespace {

void walk(QQuickItem *item, QList<QQuickItem *> &out)
{
    if (!item->isVisible() || item->opacity() < 0.05)
        return;
    out << item;
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        walk(child, out);
}

// past the edge of the button, field or card it sits on
bool spills(QQuickItem *item, const QRectF &rect)
{
    for (QQuickItem *box = item->parentItem(); box && box->parentItem(); box = box->parentItem()) {
        if (box->width() > 0 && box->inherits("QQuickRectangle")) {
            const QRectF bounds = box->mapRectToScene(QRectF(0, 0, box->width(), box->height()));
            return rect.right() > bounds.right() + 1.5 || rect.left() < bounds.left() - 1.5;
        }
    }
    return false;
}

// samples of a font are cut on purpose
bool isSample(QQuickItem *item)
{
    for (; item; item = item->parentItem())
        if (QByteArray(item->metaObject()->className()).startsWith("FontsTile"))
            return true;
    return false;
}

QStringList misfits(QQuickView *view)
{
    QList<QQuickItem *> items;
    walk(view->rootObject(), items);
    QStringList found;
    for (QQuickItem *item : std::as_const(items)) {
        const QString text = item->property("text").toString();
        if (!item->inherits("QQuickText") || text.trimmed().isEmpty() || isSample(item))
            continue;
        const qreal drawn = item->property("contentWidth").toReal();
        const int align = item->property("effectiveHorizontalAlignment").toInt();
        const qreal x = align == Qt::AlignRight ? item->width() - drawn
                      : align == Qt::AlignHCenter ? (item->width() - drawn) / 2 : 0;
        const QRectF rect = item->mapRectToScene(QRectF(x, 0, drawn, 1));
        // Text.Wrap splits a word that does not fit its line in two
        const QFontMetricsF metrics(item->property("font").value<QFont>());
        bool broken = false;
        if (item->property("wrapMode").toInt() == 4 /* Text.Wrap */)
            for (const QString &word : text.split(QRegularExpression(QStringLiteral("[\\s-]+")), Qt::SkipEmptyParts))
                broken = broken || metrics.horizontalAdvance(word) > item->width() + 1.5;
        QString why;
        if (broken)
            why = QStringLiteral("word broken");
        else if (item->property("truncated").toBool())
            why = QStringLiteral("cut");
        else if (drawn > item->width() + 1.5)
            why = QStringLiteral("wider than its place");
        else if (rect.right() > view->width() + 1 || rect.left() < -1)
            why = QStringLiteral("outside the window");
        else if (spills(item, rect))
            why = QStringLiteral("past its card");
        if (!why.isEmpty())
            found << why + QStringLiteral(": ") + text;
    }
    return found;
}

} // namespace

class TestTextFit : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // gettext translates nothing in the C locale the build runs in
        if (!std::setlocale(LC_ALL, "en_US.UTF-8"))
            QSKIP("no en_US.UTF-8 locale here");
        KLocalizedString::setApplicationDomain("raye-settings");
        KLocalizedString::addDomainLocaleDir("raye-settings", QStringLiteral(BUILD_DIR "/locale"));
    }

    void pages_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("file");
        QTest::addColumn<int>("width");
        QTest::addColumn<QString>("title");
        const struct { const char *name, *file; int width; } pages[] = {
            {"home", "frame/HomeView.qml", 641},
            {"home-wide", "frame/HomeView.qml", 1008},
            {"advanced-network", "pages/network/AdvancedNetworkPage.qml", 520},
            {"mouse-pointer", "pages/accessibility/MousePointerPage.qml", 520},
            {"installed-apps", "pages/apps/InstalledAppsPage.qml", 520},
            {"personalization", "pages/personalization/PersonalizationPage.qml", 520},
            {"themes", "pages/personalization/ThemesPage.qml", 520},
            {"taskbar", "pages/personalization/TaskbarPage.qml", 520},
            {"fonts", "pages/personalization/FontsPage.qml", 520},
            {"focus", "pages/system/FocusPage.qml", 520},
            {"network", "pages/network/NetworkPage.qml", 520},
            {"gaming", "pages/gaming/GamingPage.qml", 520},
            {"touchpad", "pages/devices/TouchpadPage.qml", 520},
            {"update", "pages/update/UpdatePage.qml", 520},
            {"colors", "pages/personalization/ColorsPage.qml", 520},
            {"shapes", "pages/personalization/ShapesPage.qml", 520},
            {"start", "pages/personalization/StartPage.qml", 520},
            {"title-bars", "pages/personalization/WindowFramesPage.qml", 520},
            {"icons", "pages/personalization/IconsPage.qml", 520},
            {"my-look", "pages/personalization/MyLookPage.qml", 520},
            {"background", "pages/personalization/BackgroundPage.qml", 520},
            {"windows-programs", "pages/gaming/WindowsProgramsPage.qml", 520},
            {"anticheat", "pages/gaming/AntiCheatPage.qml", 520},
            {"controllers", "pages/gaming/ControllersPage.qml", 520},
            {"troubleshoot", "pages/system/TroubleshootPage.qml", 520},
        };
        for (const QString language : {QStringLiteral("de"), QStringLiteral("fr"), QStringLiteral("ru"), QStringLiteral("hu"), QStringLiteral("uk")})
            for (const auto &page : pages)
                QTest::addRow("%s-%s", qPrintable(language), page.name)
                    << language << QString::fromLatin1(page.file) << page.width << QString();
        // the launch screen's cards are 300 wide whatever the window
        QTest::addRow("ru-hero-card-title")
            << QStringLiteral("ru") << QStringLiteral("frame/HeroCard.qml") << 300
            << QStringLiteral("У вас установлена последняя версия");
    }

    void pages()
    {
        QFETCH(QString, language);
        QFETCH(QString, file);
        QFETCH(int, width);
        QFETCH(QString, title);
        KLocalizedString::setLanguages({language});
        // without the catalogue the test would read English and prove nothing
        const QString english = QStringLiteral("Select a theme to apply");
        QVERIFY(i18nc("@title:group", "Select a theme to apply") != english);

        QQuickView view;
        view.engine()->rootContext()->setContextObject(new KLocalizedContext(view.engine()));
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(width, 2400);
        view.setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/") + file));
        QCOMPARE(view.status(), QQuickView::Ready);
        if (!title.isEmpty())
            view.rootObject()->setProperty("title", title);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QTest::qWait(200);
        QList<QQuickItem *> items;
        walk(view.rootObject(), items);
        for (QQuickItem *item : std::as_const(items))
            if (item->property("expanded").typeId() == QMetaType::Bool)
                item->setProperty("expanded", true);
        QTest::qWait(500);
        // one picture per page for a person to look at, when asked for
        const QString shots = qEnvironmentVariable("RAYE_TEXTFIT_SHOTS");
        if (!shots.isEmpty())
            view.grabWindow().save(shots + QLatin1Char('/') + QString::fromLatin1(QTest::currentDataTag()) + QStringLiteral(".png"));
        const QStringList found = misfits(&view);
        QVERIFY2(found.isEmpty(), qPrintable(QLatin1Char('\n') + found.join(QLatin1Char('\n'))));
    }
};

QTEST_MAIN(TestTextFit)
#include "test_textfit.moc"
