// SPDX-License-Identifier: GPL-3.0-or-later
// The top of the launch screen: who is signed in, the Raye account card and
// the Raye Update card. No text leaves its own column or card, whatever the
// window's width (a scaled display is a narrower one), the length of the
// email and of the translations, and the reading direction.
#include "router.h"

#include <KLocalizedContext>
#include <KLocalizedString>
#include <QFile>
#include <QKeyEvent>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

bool isA(const QQuickItem *item, const char *type)
{
    return QByteArray(item->metaObject()->className()).startsWith(type);
}

QList<QQuickItem *> visibleOf(QQuickItem *root, const char *type)
{
    QList<QQuickItem *> out;
    if (!root || !root->isVisible())
        return out;
    if (isA(root, type))
        out << root;
    const auto children = root->childItems();
    for (QQuickItem *child : children)
        out << visibleOf(child, type);
    return out;
}

QRectF inScene(const QQuickItem *item)
{
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

// every text is inside the card, and drawn inside its own box
QString textOutside(QQuickItem *card)
{
    const QRectF room = inScene(card).adjusted(-1, -1, 1, 1);
    const auto texts = visibleOf(card, "QQuickText");
    for (QQuickItem *text : texts) {
        const QString what = text->property("text").toString();
        if (what.isEmpty())
            continue;
        if (!room.contains(inScene(text)))
            return what + u" is outside its card"_s;
        if (text->property("contentWidth").toReal() > text->width() + 1)
            return what + u" is wider than its place"_s;
    }
    return {};
}

} // namespace

class TestHomeHeader : public QObject
{
    Q_OBJECT

private:
    // the launch screen in a window
    static std::unique_ptr<QQuickView> home(Router &router, bool mirrored, bool besidePane = false)
    {
        QFile layout(QStringLiteral(LAYOUT_FILE));
        if (!layout.open(QIODevice::ReadOnly))
            return nullptr;
        router.setLayout(parseLayout(layout.readAll(), u"en"_s));
        router.requirements().set(u"raye-account"_s, true);
        auto shown = std::make_unique<QQuickView>();
        QQuickView &view = *shown;
        view.engine()->addImportPath(QStringLiteral(SOURCE_DIR "/tests/account"));
        view.engine()->rootContext()->setContextObject(new KLocalizedContext(view.engine()));
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(1280, 800);
        auto *component = new QQmlComponent(view.engine(), &view);
        component->setData("import QtQuick\nItem { property bool mirrored: false; property bool beside: false\n"
                           "LayoutMirroring.enabled: mirrored; LayoutMirroring.childrenInherit: true\n"
                           "Loader { anchors.fill: parent; source: 'qrc:/qt/qml/org/raye/settings/frame/HomeView.qml'; onLoaded: item.besidePane = beside } }",
                           QUrl(u"qrc:/test.qml"_s));
        QObject *root = component->createWithInitialProperties({{u"mirrored"_s, mirrored}, {u"beside"_s, besidePane}});
        if (!root) {
            qWarning() << component->errorString();
            return nullptr;
        }
        view.setContent(QUrl(), component, root);
        view.show();
        return shown;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain("raye-settings");
    }

    void textStaysInItsCard_data()
    {
        QTest::addColumn<bool>("signedIn");
        QTest::addColumn<bool>("mirrored");
        QTest::addColumn<QString>("link");
        QTest::addColumn<bool>("besidePane");
        const QString longest = u"Управление учётной записью и устройствами"_s;
        for (const bool beside : {false, true})
            for (const bool in : {true, false})
                for (const bool mirrored : {false, true})
                    for (const QString &link : {QString(), longest})
                        QTest::addRow("%s, %s, %s, %s", beside ? "beside the pane" : "alone", in ? "signed in" : "local",
                                      mirrored ? "right to left" : "left to right", link.isEmpty() ? "English" : "long links")
                            << in << mirrored << link << beside;
    }

    void textStaysInItsCard()
    {
        QFETCH(bool, signedIn);
        QFETCH(bool, mirrored);
        QFETCH(QString, link);
        QFETCH(bool, besidePane);

        Router router;
        const auto shown = home(router, mirrored, besidePane);
        QVERIFY(shown);
        QQuickView &view = *shown;

        auto *account = view.engine()->singletonInstance<QObject *>("org.raye.account", "RayeAccount");
        QVERIFY(account);
        account->setProperty("displayName", u"Somebody With Quite A Long Name"_s);
        account->setProperty("email", u"somebody.with.quite.a.long.name@mail.example.org"_s);
        account->setProperty("signedIn", signedIn);
        QTest::qWait(50);

        const auto user = visibleOf(view.rootObject(), "UserCard");
        const auto raye = visibleOf(view.rootObject(), "RayeAccountCard");
        const auto update = visibleOf(view.rootObject(), "UpdateCard");
        QCOMPARE(user.size(), besidePane ? 0 : 1);
        QCOMPARE(raye.size(), 1);
        QCOMPARE(update.size(), 1);

        auto links = visibleOf(raye.first(), "HyperlinkButton");
        if (!besidePane) {
            QCOMPARE(user.first()->property("secondLine").toString().contains(u'@'), signedIn);
            links += visibleOf(user.first(), "HyperlinkButton");
        }
        // "Manage your account" is offered once, and there is a link
        // (beside the pane, a local account is managed from the pane's card)
        const auto manage = std::count_if(links.cbegin(), links.cend(), [](QQuickItem *l) {
            return l->property("text").toString() == u"Manage your account"_s;
        });
        QCOMPARE(manage, besidePane && !signedIn ? 0 : 1);
        QVERIFY(!links.isEmpty());
        if (!link.isEmpty())
            for (QQuickItem *l : std::as_const(links))
                l->setProperty("text", link);

        for (const int width : {1280, 1000, 960, 912, 900, 800, 700, 640, 500, 420}) {
            view.resize(width, 800);
            QTest::qWait(30);
            for (QQuickItem *card : user + raye + update) {
                const QString wrong = textOutside(card);
                QVERIFY2(wrong.isEmpty(), qPrintable(u"%1 px: %2"_s.arg(width).arg(wrong)));
            }
            QVERIFY2(!inScene(besidePane ? update.first() : user.first()).intersects(inScene(raye.first())),
                     qPrintable(QString::number(width)));
            for (QQuickItem *l : std::as_const(links))
                QVERIFY2(l->width() >= 20 && l->height() >= 20, qPrintable(u"%1 px: the link is gone"_s.arg(width)));
        }
    }

    // a longer language gets a taller card, not "..." in the sentence
    void aLongMessageIsReadWhole()
    {
        Router router;
        const auto shown = home(router, false, true);
        QVERIFY(shown);
        QQuickView &view = *shown;
        const auto cards = visibleOf(view.rootObject(), "RayeAccountCard");
        QCOMPARE(cards.size(), 1);
        const QString french = u"Connectez-vous pour garder les mêmes paramètres et la même image sur tous vos PC. "
                               "Ce n'est pas nécessaire pour utiliser Raye."_s;
        QVERIFY(cards.first()->setProperty("message", french));
        for (const int width : {1280, 1000, 900, 800, 700, 640, 420}) {
            view.resize(width, 800);
            QTest::qWait(30);
            const auto texts = visibleOf(cards.first(), "QQuickText");
            const auto message = std::find_if(texts.cbegin(), texts.cend(), [&french](QQuickItem *text) {
                return text->property("text").toString() == french;
            });
            QVERIFY(message != texts.cend());
            QVERIFY2(!(*message)->property("truncated").toBool(), qPrintable(u"%1 px: the sentence is cut"_s.arg(width)));
            const QString wrong = textOutside(cards.first());
            QVERIFY2(wrong.isEmpty(), qPrintable(u"%1 px: %2"_s.arg(width).arg(wrong)));
        }
    }

    // typing on the launch screen searches; Escape and Delete are not text
    void onlyTextStartsASearch()
    {
        Router router;
        const auto view = home(router, false);
        QVERIFY(view);
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
        const auto fields = visibleOf(view->rootObject(), "SearchField");
        QCOMPARE(fields.size(), 1);
        QQuickItem *page = view->rootObject()->childItems().first()->property("item").value<QQuickItem *>();
        QVERIFY(page);
        const auto press = [page](int key, const QString &text) {
            QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, text);
            QCoreApplication::sendEvent(page, &event);
        };
        press(Qt::Key_Escape, u"\x1b"_s);
        press(Qt::Key_Delete, u"\x7f"_s);
        press(Qt::Key_Space, u" "_s);
        QCOMPARE(fields.first()->property("text").toString(), QString());
        press(Qt::Key_D, u"d"_s);
        QCOMPARE(fields.first()->property("text").toString(), u"d"_s);
    }

    // beside the pane the account, the search and the categories are over
    // there: the page has its title and the cards, and hands typed keys on
    void besideThePaneNothingShowsTwice()
    {
        Router router;
        const auto view = home(router, false, true);
        QVERIFY(view);
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
        QQuickItem *root = view->rootObject();
        for (const char *type : {"SearchField", "CategoryTile", "UserCard"})
            QCOMPARE(visibleOf(root, type).size(), 0);
        QCOMPARE(visibleOf(root, "UpdateCard").size(), 1);
        QQuickItem *page = root->childItems().first()->property("item").value<QQuickItem *>();
        QVERIFY(page);
        QSignalSpy typed(page, SIGNAL(typed(QString)));
        QKeyEvent event(QEvent::KeyPress, Qt::Key_D, Qt::NoModifier, u"d"_s);
        QCoreApplication::sendEvent(page, &event);
        QCOMPARE(typed.size(), 1);
        QCOMPARE(typed.first().first().toString(), u"d"_s);
    }
};

QTEST_MAIN(TestHomeHeader)
#include "test_homeheader.moc"
