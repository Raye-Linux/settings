// SPDX-License-Identifier: GPL-3.0-or-later
// Buttons one below another at the right of a page are one column: the same
// width, the same right edge, no cut word. Every page is opened, with its
// groups unfolded, and only what is on the screen is measured.
#include <KLocalizedContext>
#include <KLocalizedString>
#include <QDirIterator>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QTest>

#include <clocale>

namespace {

constexpr int s_width = 1008;
constexpr qreal s_same = 0.6; // rounding to whole pixels
const QString s_module = QStringLiteral(":/qt/qml/org/raye/settings/");

struct Shown {
    QString text;
    QRectF rect;
    int fromRight = 0; // 0 for the last button of its row
    bool cut = false;
};

bool isButton(QQuickItem *item)
{
    return QByteArray(item->metaObject()->className()).startsWith("Button_QMLTYPE")
        && !item->property("text").toString().isEmpty();
}

// a message bar and the band with the PC's name are not rows of the list
bool isApart(QQuickItem *item)
{
    for (; item; item = item->parentItem()) {
        const QByteArray type(item->metaObject()->className());
        if (type.startsWith("InfoBar_QMLTYPE") || type.startsWith("AboutBanner_QMLTYPE"))
            return true;
    }
    return false;
}

bool isCut(QQuickItem *item)
{
    if (item->property("truncated").toBool())
        return true;
    const auto children = item->childItems();
    return std::any_of(children.begin(), children.end(), isCut);
}

void walk(QQuickItem *item, QList<QQuickItem *> &out)
{
    if (!item->isVisible() || item->opacity() < 0.05)
        return;
    out << item;
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        walk(child, out);
}

QList<Shown> rightButtons(QQuickItem *root)
{
    QList<QQuickItem *> items;
    walk(root, items);
    QList<Shown> all;
    for (QQuickItem *item : std::as_const(items))
        if (isButton(item) && !isApart(item))
            all << Shown{item->property("text").toString(), item->mapRectToScene(QRectF(0, 0, item->width(), item->height())), 0, isCut(item)};
    for (Shown &one : all)
        for (const Shown &other : std::as_const(all))
            if (other.rect.left() >= one.rect.right() && qAbs(other.rect.center().y() - one.rect.center().y()) < 8)
                ++one.fromRight;
    // what stands on the left (under a banner, a wrapped row) is no column at the right
    all.removeIf([](const Shown &one) { return one.rect.right() < s_width * 0.6; });
    return all;
}

QStringList uneven(const QList<Shown> &buttons)
{
    QStringList found;
    for (int place = 0; place < 3; ++place) {
        QList<Shown> column;
        for (const Shown &one : buttons)
            if (one.fromRight == place)
                column << one;
        const bool width = std::any_of(column.begin(), column.end(), [&](const Shown &one) {
            return qAbs(one.rect.width() - column.first().rect.width()) > s_same;
        });
        const bool height = std::any_of(column.begin(), column.end(), [&](const Shown &one) {
            return qAbs(one.rect.height() - column.first().rect.height()) > s_same;
        });
        const bool edge = std::any_of(column.begin(), column.end(), [&](const Shown &one) {
            return qAbs(one.rect.right() - column.first().rect.right()) > s_same;
        });
        if (!width && !height && !edge)
            continue;
        QStringList said;
        if (height)
            for (const Shown &one : std::as_const(column))
                said << QStringLiteral("%1 [%2 high]").arg(one.text).arg(one.rect.height(), 0, 'f', 0);
        for (const Shown &one : std::as_const(column))
            said << QStringLiteral("%1 [%2 wide, ends at %3]").arg(one.text).arg(one.rect.width(), 0, 'f', 0).arg(one.rect.right(), 0, 'f', 0);
        found << (height ? QStringLiteral("height: ") : width && edge ? QStringLiteral("width and edge: ") : width ? QStringLiteral("width: ") : QStringLiteral("edge: "))
                + said.join(QStringLiteral(", "));
    }
    for (const Shown &one : buttons)
        if (one.cut)
            found << QStringLiteral("cut: ") + one.text;
    return found;
}

} // namespace

class TestButtonColumns : public QObject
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

    // cards, open groups and rows with two buttons, as pages with real data mix them
    void rowsOfEveryKind()
    {
        QQuickView view;
        view.engine()->rootContext()->setContextObject(new KLocalizedContext(view.engine()));
        QQmlComponent component(view.engine());
        component.setData(R"(
            import QtQuick
            import QtQuick.Layouts
            import org.raye.settings
            PageScaffold {
                width: 1008; height: 900; title: "Test"
                property alias shortText: first.buttonText
                property bool longRow: true
                property int more: 0
                ButtonCard { id: first; title: "One"; buttonText: "Go" }
                Card { title: "Two"; RowLayout { Button { text: "Remove it" } Button { text: "Set" } } }
                ToggleCard { objectName: "toggle"; title: "Three" }
                Expander {
                    objectName: "group"; title: "Four"; expanded: true
                    ExpanderRow { title: "Five"; visible: longRow; Button { text: "A longer text than the others" } }
                    ExpanderRow { title: "Six"; Button { text: "Open" } }
                }
                Repeater { model: more; ButtonCard { title: "More"; buttonText: "Another button " + index } }
            })", QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/Rows.qml")));
        QScopedPointer<QObject> made(component.create(view.engine()->rootContext()));
        auto *page = qobject_cast<QQuickItem *>(made.data());
        QVERIFY2(page, qPrintable(component.errorString()));
        view.resize(s_width, 900);
        page->setParentItem(view.contentItem());
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));

        const auto shown = [&] {
            QTest::qWait(400);
            return rightButtons(page);
        };
        const auto even = [&] {
            const QStringList found = uneven(shown());
            if (!found.isEmpty())
                qWarning().noquote() << found.join(QLatin1Char('\n'));
            return found.isEmpty();
        };
        QCOMPARE(shown().size(), 5);
        QVERIFY(even());
        const qreal edge = shown().first().rect.right();
        // a longer text makes all of them wider
        const qreal before = shown().first().rect.width();
        page->setProperty("shortText", QStringLiteral("Now this one is the longest text of the whole page"));
        QVERIFY(even());
        QVERIFY(shown().first().rect.width() > before);
        // and they go back when the long ones are gone
        page->setProperty("shortText", QStringLiteral("Go"));
        page->setProperty("longRow", false);
        QVERIFY(even());
        QCOMPARE(shown().first().rect.width(), 80);
        // rows that come and go with a list
        page->setProperty("more", 5);
        QVERIFY(even());
        QCOMPARE(shown().size(), 9);
        page->setProperty("more", 0);
        QVERIFY(even());
        QCOMPARE(shown().first().rect.width(), 80);
        // folding a group does not move the buttons of the cards
        page->findChild<QQuickItem *>(QStringLiteral("group"))->setProperty("expanded", false);
        QCOMPARE(shown().size(), 3);
        QCOMPARE(shown().first().rect.right(), edge);
    }

    void pages_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("file");
        QStringList files;
        QDirIterator it(s_module + QStringLiteral("pages"), {QStringLiteral("*Page.qml")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            files << it.next().mid(s_module.size());
        files.sort();
        QVERIFY(files.size() > 80);
        for (const char *language : {"en_US", "fr", "de", "ru"})
            for (const QString &file : std::as_const(files))
                QTest::addRow("%s-%s", language, qPrintable(file.section(QLatin1Char('/'), 1).chopped(4)))
                    << QString::fromLatin1(language) << file;
    }

    void pages()
    {
        QFETCH(QString, language);
        QFETCH(QString, file);
        KLocalizedString::setLanguages({language});

        QQuickView view;
        view.engine()->rootContext()->setContextObject(new KLocalizedContext(view.engine()));
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(s_width, 3000);
        view.setColor(QColor(0x1b, 0x1a, 0x1f)); // for the pictures
        view.setSource(QUrl(QStringLiteral("qrc") + s_module + file));
        if (view.status() != QQuickView::Ready)
            QSKIP("needs values from the page before it");
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QTest::qWait(60);
        QList<QQuickItem *> items;
        walk(view.rootObject(), items);
        bool unfolds = false;
        for (QQuickItem *item : std::as_const(items))
            if (item->property("expanded").typeId() == QMetaType::Bool)
                unfolds = item->setProperty("expanded", true) || unfolds;
        QTest::qWait(unfolds ? 350 : 20);
        // a busy computer lays a page out over several frames
        QStringList found;
        (void)QTest::qWaitFor([&] {
            found = uneven(rightButtons(view.rootObject()));
            return found.isEmpty();
        }, 2000);
        const QString pictures = qEnvironmentVariable("RAYE_BUTTON_PICTURES");
        if (!pictures.isEmpty())
            view.grabWindow().save(pictures + QLatin1Char('/') + QString::fromLatin1(QTest::currentDataTag()).replace(QLatin1Char('/'), QLatin1Char('-')) + QStringLiteral(".png"));
        QVERIFY2(found.isEmpty(), qPrintable(QLatin1Char('\n') + found.join(QLatin1Char('\n'))));
    }
};

QTEST_MAIN(TestButtonColumns)
#include "test_buttoncolumns.moc"
