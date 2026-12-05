// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktopenvironment.h"
#include "hyprlandshell.h"

#include <KLocalizedContext>
#include <QDir>
#include <QFile>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

namespace {
QQuickItem *named(QQuickItem *item, const QString &name)
{
    if (!item)
        return nullptr;
    if (item->objectName() == name)
        return item;
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        if (QQuickItem *found = named(child, name))
            return found;
    return nullptr;
}
} // namespace

class TestHyprlandShell : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;

    QString path(const QString &name) const { return m_dir->filePath(name); }

    void script(const QString &name, const QByteArray &body)
    {
        QFile f(path(name));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("#!/bin/sh\ncd '" + m_dir->path().toUtf8() + "'\n" + body);
        f.close();
        QVERIFY(f.setPermissions(f.permissions() | QFile::ExeOwner));
    }

    void writeTool(bool knowsShell = true)
    {
        script(QStringLiteral("tool"), knowsShell ? QByteArray(
            "echo \"tool $*\" >> calls\n"
            "[ \"$1\" = shell ] || exit 2\n"
            "case \"${2:-}\" in\n"
            "\"\") if [ -e chosen ] && [ -x dms ]; then echo dms; else echo raye; fi ;;\n"
            "dms) [ -x dms ] || exit 1; : > chosen ;;\n"
            "raye) rm -f chosen ;;\n"
            "esac\n") : QByteArray("echo usage >&2\nexit 2\n"));
    }

    void writeHelper(int code)
    {
        script(QStringLiteral("helper"), "echo \"helper $*\" >> calls\n"
               + (code == 0 ? QByteArray("printf '#!/bin/sh\\n' > dms && chmod +x dms\n") : QByteArray())
               + "exit " + QByteArray::number(code) + "\n");
    }

    QStringList calls(bool changesOnly = true) const
    {
        QFile f(path(QStringLiteral("calls")));
        if (!f.open(QIODevice::ReadOnly))
            return {};
        QStringList all = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (changesOnly)
            all.removeAll(QStringLiteral("tool shell"));
        return all;
    }

    std::unique_ptr<HyprlandShell> make()
    {
        auto shell = std::make_unique<HyprlandShell>();
        shell->setCommands({path(QStringLiteral("tool"))}, {path(QStringLiteral("helper"))}, path(QStringLiteral("dms")));
        return shell;
    }

private Q_SLOTS:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        writeTool();
        writeHelper(0);
    }

    void rayesShellIsTheDefault()
    {
        auto shell = make();
        QVERIFY(shell->supported());
        QVERIFY(!shell->dms());
        QCOMPARE(shell->busy(), QString());
        QVERIFY(!shell->setDms(false));
        QVERIFY(calls().isEmpty());
    }

    void anOlderHyprlandSessionOffersNothing()
    {
        writeTool(false);
        auto shell = make();
        QVERIFY(!shell->supported());
        QVERIFY(!shell->setDms(true));
        shell->setCommands({path(QStringLiteral("nothing-here"))}, {path(QStringLiteral("helper"))}, path(QStringLiteral("dms")));
        QVERIFY(!shell->supported());
    }

    void turningItOnInstallsFirstThenTellsTheSession()
    {
        auto shell = make();
        QSignalSpy finished(shell.get(), &HyprlandShell::finished);
        QVERIFY(shell->setDms(true));
        QCOMPARE(shell->busy(), QStringLiteral("installing"));
        QVERIFY(!shell->setDms(false));
        QVERIFY(finished.wait(5000));
        QCOMPARE(finished.first().at(0).toBool(), true);
        QCOMPARE(calls(), (QStringList{QStringLiteral("helper install"), QStringLiteral("tool shell dms")}));
        QVERIFY(shell->dms());
        QCOMPARE(shell->busy(), QString());
    }

    void turningItOffGoesBackToRayesShellWithoutAPassword()
    {
        auto shell = make();
        QSignalSpy finished(shell.get(), &HyprlandShell::finished);
        QVERIFY(shell->setDms(true));
        QVERIFY(finished.wait(5000));
        QFile::remove(path(QStringLiteral("calls")));
        QVERIFY(shell->setDms(false));
        QCOMPARE(shell->busy(), QStringLiteral("switching"));
        QVERIFY(finished.wait(5000));
        QCOMPARE(calls(), QStringList{QStringLiteral("tool shell raye")});
        QVERIFY(!shell->dms());
        QFile::remove(path(QStringLiteral("calls")));
        QVERIFY(shell->setDms(true));
        QVERIFY(finished.wait(5000));
        QCOMPARE(calls(), QStringList{QStringLiteral("tool shell dms")});
        QVERIFY(shell->dms());
    }

    void aFailedInstallChangesNothing_data()
    {
        QTest::addColumn<int>("code");
        QTest::addColumn<bool>("dismissed");
        QTest::newRow("no network") << 3 << false;
        QTest::newRow("password box closed") << 126 << true;
    }

    void aFailedInstallChangesNothing()
    {
        QFETCH(int, code);
        QFETCH(bool, dismissed);
        writeHelper(code);
        auto shell = make();
        QSignalSpy finished(shell.get(), &HyprlandShell::finished);
        QVERIFY(shell->setDms(true));
        QVERIFY(finished.wait(5000));
        QCOMPARE(finished.first().at(0).toBool(), false);
        QCOMPARE(finished.first().at(1).toBool(), dismissed);
        QCOMPARE(calls(), QStringList{QStringLiteral("helper install")});
        QVERIFY(!shell->dms());
        QCOMPARE(shell->busy(), QString());
    }

    void thePageOffersTheSwitchOnlyWithHyprland()
    {
        const QString sessions = path(QStringLiteral("sessions"));
        QDir().mkpath(sessions);
        QVERIFY(QFile(sessions + QStringLiteral("/plasma.desktop")).open(QIODevice::WriteOnly));
        DesktopEnvironment desktops(sessions, {}, QStringLiteral("KDE"), QStringLiteral("2"),
                                    path(QStringLiteral("settingsrc")), {}, {}, {});
        auto shell = make();
        QQuickView view;
        view.engine()->rootContext()->setContextObject(new KLocalizedContext(view.engine()));
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(1120, 1400);
        view.setInitialProperties({{QStringLiteral("desktops"), QVariant::fromValue(&desktops)},
                                   {QStringLiteral("shell"), QVariant::fromValue(shell.get())}});
        view.setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/personalization/DesktopEnvironmentPage.qml")));
        QCOMPARE(view.status(), QQuickView::Ready);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QQuickItem *card = named(view.rootObject(), QStringLiteral("dmsShell"));
        QVERIFY(card);
        QVERIFY(!card->isVisible());

        QVERIFY(QFile(sessions + QStringLiteral("/raye-hyprland.desktop")).open(QIODevice::WriteOnly));
        desktops.refresh();
        QTRY_VERIFY(card->isVisible());
        QVERIFY(!card->property("checked").toBool());

        QSignalSpy finished(shell.get(), &HyprlandShell::finished);
        QMetaObject::invokeMethod(card, "click");
        QVERIFY(card->property("checked").toBool());
        QVERIFY(!card->isEnabled());
        QVERIFY(card->property("description").toString().startsWith(QLatin1String("Downloading")));
        QVERIFY(finished.wait(5000));
        QCOMPARE(calls(), (QStringList{QStringLiteral("helper install"), QStringLiteral("tool shell dms")}));
        QTRY_VERIFY(card->isEnabled());
        QVERIFY(card->property("checked").toBool());

        QMetaObject::invokeMethod(card, "click");
        QVERIFY(finished.wait(5000));
        QCOMPARE(calls().last(), QStringLiteral("tool shell raye"));
        QTRY_VERIFY(!card->property("checked").toBool());

        QFile::remove(path(QStringLiteral("dms")));
        writeHelper(3);
        QMetaObject::invokeMethod(card, "click");
        QVERIFY(finished.wait(5000));
        QTRY_VERIFY(!card->property("checked").toBool());
        QVERIFY(card->property("description").toString().contains(QLatin1String("couldn't be set up")));
    }
};

QTEST_MAIN(TestHyprlandShell)
#include "test_hyprlandshell.moc"
