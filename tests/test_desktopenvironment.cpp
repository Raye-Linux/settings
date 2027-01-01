// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Desktop environment: which desktop the session is,
// which ones are installed, what the next sign-in opens, what is installed
// first, a switch right now (the apps written down for the other desktop,
// one sign-in armed, the session left, taken back when an app stays open),
// what is never removed by itself, and the page as the window loads it:
// two cards, the save-your-work note and the open apps on the page itself,
// no dialog, the transition, and sign out now or later.
//
// Nothing here touches the PC: the session files are in a folder of the
// test's own, the helper is a small script that writes down its calls and
// packages "install" by dropping a session file there.
#include "desktopenvironment.h"
#include "router.h"
#include "wallethandoff.h"

#include <KConfig>
#include <LayerShellQt/Window>
#include <QQuickWindow>
#include <QScreen>
#include <QGuiApplication>
#include <KConfigGroup>
#include <KLocalizedContext>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <memory>

namespace {

QStringList qmlWarnings;

void collect(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (type != QtDebugMsg && type != QtInfoMsg
        && (qstrcmp(context.category, "qml") == 0 || qstrncmp(context.category, "qt.qml", 6) == 0
            || message.contains(QLatin1String("qrc:")))) {
        qmlWarnings << message;
    }
    fprintf(stderr, "%s\n", qPrintable(message));
}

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

class TestDesktopEnvironment : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    // what the fake package manager was asked: "install raye-hyprland"
    QStringList m_packageCalls;
    bool m_packagesWork = true;
    // what the fake app list says is open, and the sessions left
    QStringList m_openIds{QStringLiteral("org.kde.kate"), QStringLiteral("org.raye.settings"), QStringLiteral("bad/id")};
    QStringList m_left;

    QString path(const QString &name) const { return m_dir.filePath(name); }
    QString sessions() const { return path(QStringLiteral("sessions")); }

    void touch(const QString &file)
    {
        QDir().mkpath(sessions());
        QFile f(sessions() + QLatin1Char('/') + file);
        QVERIFY(f.open(QIODevice::WriteOnly));
    }

    void writeHelper(int code)
    {
        QFile f(path(QStringLiteral("helper")));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("#!/bin/sh\necho \"$@\" >> '" + path(QStringLiteral("calls")).toUtf8() + "'\nexit " + QByteArray::number(code) + "\n");
        f.close();
        QVERIFY(f.setPermissions(f.permissions() | QFile::ExeOwner));
    }

    QStringList calls() const
    {
        QFile f(path(QStringLiteral("calls")));
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    }

    QString m_preview;

    DesktopEnvironment::PackageRunner fakePackages()
    {
        return [this](const QString &operation, const QStringList &names, std::function<void(int)> progress,
                      std::function<void(bool, const QString &)> done) {
            m_packageCalls << operation + QLatin1Char(' ') + names.join(QLatin1Char(' '));
            progress(40);
            if (operation == QLatin1String("preview")) {
                QTimer::singleShot(0, [done, this] { done(m_packagesWork, m_preview); });
                return;
            }
            if (operation == QLatin1String("remove-exact")) {
                if (m_packagesWork && names.contains(QLatin1String("raye-gnome")))
                    QFile::remove(sessions() + QLatin1Char('/') + QStringLiteral("gnome.desktop"));
                QTimer::singleShot(0, [done, this] { done(m_packagesWork, QString()); });
                return;
            }
            if (m_packagesWork) {
                for (const QString &name : names) {
                    const QString file = name == QLatin1String("raye-hyprland") ? QStringLiteral("raye-hyprland.desktop")
                                       : name == QLatin1String("raye-plasma-standard") ? QStringLiteral("raye-plasma-standard.desktop")
                                                                                       : QStringLiteral("plasma.desktop");
                    if (operation == QLatin1String("install"))
                        touch(file);
                    else
                        QFile::remove(sessions() + QLatin1Char('/') + file);
                }
            }
            QTimer::singleShot(0, [done, this] { done(m_packagesWork, m_packagesWork ? QString() : QStringLiteral("no network")); });
        };
    }

    std::unique_ptr<DesktopEnvironment> make(const QString &xdgCurrentDesktop, const QString &session = QStringLiteral("2"))
    {
        return std::make_unique<DesktopEnvironment>(
            sessions(), QStringList{path(QStringLiteral("helper"))}, xdgCurrentDesktop, session, QStringLiteral("raye-settingsrc"),
            fakePackages(),
            [this](const QString &, std::function<void(const QStringList &)> done) {
                QTimer::singleShot(0, [this, done] { done(m_openIds); });
            },
            [this](const QString &desktop) { m_left << desktop; });
    }

    QString makeWallet()
    {
        const QString folder = path(QStringLiteral("kwalletd"));
        QDir().mkpath(folder);
        QFile kwl(folder + QStringLiteral("/kdewallet.kwl"));
        kwl.open(QIODevice::WriteOnly);
        QFile salt(folder + QStringLiteral("/kdewallet.salt"));
        salt.open(QIODevice::WriteOnly);
        salt.write(QByteArray(56, 's'));
        return folder;
    }
    QString fakeChkpwd()
    {
        const QString chk = path(QStringLiteral("chkpwd"));
        QFile f(chk);
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write("#!/bin/sh\n[ \"$(tr -d '\\000')\" = right ]\n");
        f.close();
        f.setPermissions(f.permissions() | QFile::ExeOwner);
        return chk;
    }

    QByteArray restoreWritten() const
    {
        QFile f(DesktopEnvironment::restoreFile());
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("raye-settings");
        QVERIFY(m_dir.isValid());
        qputenv("XDG_CONFIG_HOME", path(QStringLiteral("config")).toUtf8());
        qputenv("HOME", path(QStringLiteral("home")).toUtf8());
        qputenv("XDG_STATE_HOME", path(QStringLiteral("state")).toUtf8());
        qputenv("XDG_DATA_DIRS", path(QStringLiteral("share")).toUtf8());
        qputenv("XDG_DATA_HOME", path(QStringLiteral("share-home")).toUtf8());
        QDir().mkpath(path(QStringLiteral("share/applications")));
        QFile kate(path(QStringLiteral("share/applications/org.kde.kate.desktop")));
        QVERIFY(kate.open(QIODevice::WriteOnly));
        kate.write("[Desktop Entry]\nType=Application\nName=Kate\nName[fr]=Kate\nExec=kate\n");
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
    }

    void init()
    {
        QDir(path(QStringLiteral("config"))).removeRecursively();
        QDir(sessions()).removeRecursively();
        QDir().mkpath(path(QStringLiteral("config")));
        QFile::remove(path(QStringLiteral("calls")));
        KSharedConfig::openConfig(QStringLiteral("raye-settingsrc"))->reparseConfiguration();
        m_packageCalls.clear();
        m_packagesWork = true;
        m_left.clear();
        QFile::remove(DesktopEnvironment::restoreFile());
        writeHelper(0);
    }

    void theSessionsDesktopIsReadFromItsNames()
    {
        QCOMPARE(DesktopEnvironment::desktopOf(QStringLiteral("KDE")), QStringLiteral("plasma"));
        QCOMPARE(DesktopEnvironment::desktopOf(QStringLiteral("Hyprland")), QStringLiteral("hyprland"));
        QCOMPARE(DesktopEnvironment::desktopOf(QStringLiteral("GNOME")), QStringLiteral("gnome"));
        QCOMPARE(DesktopEnvironment::desktopOf(QStringLiteral("XFCE")), QString());
        QCOMPARE(DesktopEnvironment::packageOf(QStringLiteral("gnome")), QStringLiteral("raye-gnome"));
        QCOMPARE(DesktopEnvironment::sessionFileOf(QStringLiteral("gnome")), QStringLiteral("gnome.desktop"));
        QCOMPARE(DesktopEnvironment::desktopOf(QString()), QString());
        // KDE Plasma (standard) is Plasma too: its session says so
        QCOMPARE(DesktopEnvironment::desktopOf(QStringLiteral("KDE"), QStringLiteral("standard")), QStringLiteral("plasma-standard"));
        QCOMPARE(DesktopEnvironment::desktopOf(QStringLiteral("KDE"), QStringLiteral("raye")), QStringLiteral("plasma"));
        QCOMPARE(DesktopEnvironment::desktopOf(QStringLiteral("Hyprland"), QStringLiteral("standard")), QStringLiteral("hyprland"));
        // the session file's DesktopNames, as the theme ships it
        QFile session(QStringLiteral(SOURCE_DIR "/../theme/hyprland/session/raye-hyprland.desktop"));
        if (session.open(QIODevice::ReadOnly))
            QVERIFY(session.readAll().contains("DesktopNames=Hyprland"));
    }

    // Settings opened again by the desktop switch runs as a systemd unit,
    // without XDG_SESSION_ID: "Switch to KDE Plasma now" did nothing on
    // Hyprland (VM 130, 1.0 Beta Sundog). logind's graphical session of
    // the person is asked then.
    void theSessionIsAskedOfLogindWhenTheEnvironmentHasNone()
    {
        bool asked = false;
        const auto display = [&asked](const QString &answer) {
            return [&asked, answer] {
                asked = true;
                return answer;
            };
        };
        QCOMPARE(DesktopEnvironment::sessionOrDisplay(QStringLiteral("5"), display(QStringLiteral("9\n"))), QStringLiteral("5"));
        QVERIFY(!asked);
        QCOMPARE(DesktopEnvironment::sessionOrDisplay(QString(), display(QStringLiteral("17\n"))), QStringLiteral("17"));
        QVERIFY(asked);
        QCOMPARE(DesktopEnvironment::sessionOrDisplay(QString(), display(QString())), QString());
        QCOMPARE(DesktopEnvironment::sessionOrDisplay(QString(), display(QStringLiteral("3 --now"))), QString());
    }

    void installedIsWhatTheSessionFilesSay()
    {
        touch(QStringLiteral("plasma.desktop"));
        auto d = make(QStringLiteral("KDE"));
        QVERIFY(d->plasmaInstalled());
        QVERIFY(!d->hyprlandInstalled());
        QCOMPARE(d->current(), QStringLiteral("plasma"));
        QCOMPARE(d->next(), QStringLiteral("plasma"));
        QVERIFY(!d->signOutNeeded());
        // only Hyprland can be removed, and only when both are there
        QVERIFY(!d->canRemoveHyprland());
    }

    void choosingAnInstalledDesktopRunsTheHelperOnly()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        auto d = make(QStringLiteral("KDE"));
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QVERIFY(d->choose(QStringLiteral("hyprland")));
        QCOMPARE(d->busy(), QStringLiteral("switching"));
        QVERIFY(done.wait());
        QCOMPARE(done.first().at(0).toString(), QStringLiteral("switch"));
        QVERIFY(done.first().at(2).toBool());
        QCOMPARE(calls(), QStringList{QStringLiteral("set hyprland")});
        QVERIFY(m_packageCalls.isEmpty());
        QCOMPARE(d->next(), QStringLiteral("hyprland"));
        QVERIFY(d->signOutNeeded());
        QVERIFY(!d->canRemoveHyprland());
        // the same again does nothing
        QVERIFY(!d->choose(QStringLiteral("hyprland")));
        // and nothing but the two desktops
        QVERIFY(!d->choose(QStringLiteral("gnome")));
    }

    void aMissingDesktopIsInstalledFirst()
    {
        touch(QStringLiteral("plasma.desktop"));
        auto d = make(QStringLiteral("KDE"));
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        // choosing the next sign-in never installs by itself
        QVERIFY(!d->choose(QStringLiteral("hyprland")));
        QVERIFY(d->install(QStringLiteral("hyprland"), false));
        QCOMPARE(d->busy(), QStringLiteral("installing"));
        QCOMPARE(d->busyPercent(), 40);
        QVERIFY(done.wait());
        QCOMPARE(done.first().at(0).toString(), QStringLiteral("install"));
        QVERIFY(done.wait());
        QCOMPARE(m_packageCalls, QStringList{QStringLiteral("install raye-hyprland")});
        QCOMPARE(calls(), QStringList{QStringLiteral("set hyprland")});
        QVERIFY(d->hyprlandInstalled());
        QCOMPARE(d->next(), QStringLiteral("hyprland"));
        QVERIFY(d->plasmaInstalled());
    }

    void aFailedInstallSwitchesNothing()
    {
        touch(QStringLiteral("plasma.desktop"));
        m_packagesWork = false;
        auto d = make(QStringLiteral("KDE"));
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QVERIFY(d->install(QStringLiteral("hyprland"), true));
        QVERIFY(done.wait());
        QCOMPARE(done.first().at(0).toString(), QStringLiteral("install"));
        QVERIFY(!done.first().at(2).toBool());
        QVERIFY(m_left.isEmpty());
        QVERIFY(calls().isEmpty());
        QCOMPARE(d->next(), QStringLiteral("plasma"));
        QCOMPARE(d->busy(), QString());
    }

    void aClosedPasswordBoxIsNotAnError()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        writeHelper(126);
        auto d = make(QStringLiteral("KDE"));
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QVERIFY(d->choose(QStringLiteral("hyprland")));
        QVERIFY(done.wait());
        QVERIFY(!done.first().at(2).toBool());
        QVERIFY(done.first().at(3).toBool());
        QCOMPARE(d->next(), QStringLiteral("plasma"));
    }

    // what was chosen here counts for this session; the next session is
    // its own answer (the sign-in screen may have picked another)
    void aChoiceIsForgottenInTheNextSession()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        {
            auto d = make(QStringLiteral("KDE"), QStringLiteral("2"));
            QSignalSpy done(d.get(), &DesktopEnvironment::finished);
            d->choose(QStringLiteral("hyprland"));
            QVERIFY(done.wait());
        }
        KSharedConfig::openConfig(QStringLiteral("raye-settingsrc"))->reparseConfiguration();
        auto same = make(QStringLiteral("KDE"), QStringLiteral("2"));
        QCOMPARE(same->next(), QStringLiteral("hyprland"));
        auto later = make(QStringLiteral("KDE"), QStringLiteral("3"));
        QCOMPARE(later->next(), QStringLiteral("plasma"));
        QVERIFY(!later->signOutNeeded());
    }

    void hyprlandIsRemovedOnlyWhenItIsNotInUse()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        auto inHyprland = make(QStringLiteral("Hyprland"));
        QVERIFY(!inHyprland->canRemoveHyprland());
        QVERIFY(!inHyprland->removeHyprland());

        auto d = make(QStringLiteral("KDE"));
        QVERIFY(d->canRemoveHyprland());
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QVERIFY(d->removeHyprland());
        QCOMPARE(d->busy(), QStringLiteral("removing"));
        QVERIFY(done.wait());
        QCOMPARE(m_packageCalls, QStringList{QStringLiteral("remove raye-hyprland")});
        QVERIFY(done.first().at(2).toBool());
        QVERIFY(!d->hyprlandInstalled());
        QVERIFY(d->plasmaInstalled());
    }

    void standardPlasmaIsInstalledAndRemovedLikeHyprland()
    {
        touch(QStringLiteral("plasma.desktop"));
        auto d = make(QStringLiteral("KDE"));
        QVERIFY(!d->standardInstalled());
        QCOMPARE(DesktopEnvironment::packageOf(QStringLiteral("plasma-standard")), QStringLiteral("raye-plasma-standard"));
        QCOMPARE(DesktopEnvironment::sessionFileOf(QStringLiteral("plasma-standard")), QStringLiteral("raye-plasma-standard.desktop"));
        QCOMPARE(DesktopEnvironment::signOutCommand(QStringLiteral("plasma-standard"), QString()),
                 DesktopEnvironment::signOutCommand(QStringLiteral("plasma"), QString()));
        touch(QStringLiteral("raye-plasma-standard.desktop"));
        d->refresh();
        QVERIFY(d->standardInstalled());
        QVERIFY(d->installed(QStringLiteral("plasma-standard")));
        // never the one in use, never plasma itself
        auto inStandard = make(QStringLiteral("KDE"));
        QVERIFY(!inStandard->canRemove(QStringLiteral("plasma")));
        QVERIFY(d->canRemoveStandard());
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QVERIFY(d->remove(QStringLiteral("plasma-standard")));
        QVERIFY(done.wait());
        QCOMPARE(m_packageCalls, QStringList{QStringLiteral("remove raye-plasma-standard")});
        QVERIFY(done.first().at(2).toBool());
        QVERIFY(!d->standardInstalled());
        QVERIFY(d->plasmaInstalled());
    }

    void gnomesSettingsAppGoesWithGnome()
    {
        // a suggestion of accountsservice alone would keep it in the Start menu
        const QStringList core = DesktopEnvironment::gnomeCore();
        QVERIFY(core.contains(QStringLiteral("gnome-control-center")));
        QVERIFY(core.contains(QStringLiteral("yelp")));
        for (const QString &name : core)
            QVERIFY2(!name.startsWith(QLatin1String("raye-")), qPrintable(name));
    }

    void gnomesRemovalTakesOnlyWhatIsShown()
    {
        // gone with GNOME, but not: what was unused before, what the person
        // added, anything else of Raye's
        QStringList blockers;
        QCOMPARE(DesktopEnvironment::readPreview(QStringLiteral("S raye-gnome\nS gnome-shell\nS gdm3\nS old-library\n"
                                                                "B old-library\nM vim\nM raye-gnome\n"),
                                                 &blockers),
                 QStringList({QStringLiteral("gdm3"), QStringLiteral("gnome-shell"), QStringLiteral("raye-gnome")}));
        QVERIFY(blockers.isEmpty());
        DesktopEnvironment::readPreview(
            QStringLiteral("S raye-gnome\nS gnome-shell\nS my-extension\nS raye-shell\nM my-extension\n"), &blockers);
        QCOMPARE(blockers, QStringList({QStringLiteral("my-extension"), QStringLiteral("raye-shell")}));
    }

    void gnomeIsRemovedOnlyAfterItsListWasShown()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("gnome.desktop"));
        auto d = make(QStringLiteral("KDE"));
        m_packageCalls.clear();
        QVERIFY(!d->remove(QStringLiteral("gnome"))); // nothing was shown yet
        // something the person added needs GNOME: nothing to remove
        m_preview = QStringLiteral("S raye-gnome\nS my-extension\nM my-extension\n");
        QSignalSpy shown(d.get(), &DesktopEnvironment::removalChanged);
        d->previewRemoval();
        QVERIFY(shown.wait());
        QCOMPARE(d->removalBlockers(), QStringList{QStringLiteral("my-extension")});
        QVERIFY(d->removalList().isEmpty());
        QVERIFY(!d->remove(QStringLiteral("gnome")));
        m_preview = QStringLiteral("S raye-gnome\nS gnome-shell\n");
        d->previewRemoval();
        QVERIFY(shown.wait());
        QCOMPARE(d->removalList(), QStringList({QStringLiteral("gnome-shell"), QStringLiteral("raye-gnome")}));
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QVERIFY(d->remove(QStringLiteral("gnome")));
        QVERIFY(done.wait());
        QCOMPARE(m_packageCalls.last(), QStringLiteral("remove-exact gnome-shell raye-gnome"));
        QVERIFY(done.first().at(2).toBool());
        QVERIFY(!d->gnomeInstalled());
    }

    void myHyprlandSettingsOpenThroughTheConfigTool()
    {
        // the button runs raye-hyprland-config open, which makes the file
        // if it is not there and opens it; the guide opens in the handbook
        QCOMPARE(DesktopEnvironment::openHyprlandSettingsCommand(),
                 (QStringList{QStringLiteral("raye-hyprland-config"), QStringLiteral("open")}));
    }

    void pagesThatOnlyDriveKWinKnowTheyAreOnHyprland()
    {
        // Night light and Multitasking write KWin's settings; on Hyprland
        // they say "Available on KDE Plasma" and turn their controls off
        qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        QVERIFY(!Router::isHyprlandSession());
        qputenv("XDG_CURRENT_DESKTOP", "Hyprland");
        QVERIFY(Router::isHyprlandSession());
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        qputenv("HYPRLAND_INSTANCE_SIGNATURE", "x");
        QVERIFY(Router::isHyprlandSession());
        qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
        for (const char *page : {"NightLightPage", "MultitaskingPage"}) {
            QFile file(QStringLiteral(SOURCE_DIR "/src/qml/pages/system/%1.qml").arg(QLatin1String(page)));
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QString text = QString::fromUtf8(file.readAll());
            QVERIFY2(text.contains(QLatin1String("PlasmaOnlyNote")), page);
            QVERIFY2(text.contains(QLatin1String("enabled: !Router.onHyprland")), page);
        }
    }

    void signingOutFollowsTheDesktop()
    {
        QCOMPARE(DesktopEnvironment::signOutCommand(QStringLiteral("plasma"), QStringLiteral("2")).first(),
                 QStringLiteral("dbus:org.kde.Shutdown"));
        QCOMPARE(DesktopEnvironment::signOutCommand(QStringLiteral("hyprland"), QStringLiteral("2")),
                 QStringList({QStringLiteral("hyprctl"), QStringLiteral("dispatch"), QStringLiteral("exit")}));
        QCOMPARE(DesktopEnvironment::signOutCommand(QString(), QStringLiteral("7")),
                 QStringList({QStringLiteral("loginctl"), QStringLiteral("terminate-session"), QStringLiteral("7")}));
        QVERIFY(DesktopEnvironment::signOutCommand(QString(), QString()).isEmpty());
    }

    void thePageIsReachedFromPersonalizationAndSearch()
    {
        QFile layout(QStringLiteral(LAYOUT_FILE));
        QVERIFY(layout.open(QIODevice::ReadOnly));
        QVERIFY(layout.readAll().contains("\"component\": \"pages/personalization/DesktopEnvironmentPage.qml\""));
        QFile landing(QStringLiteral(SOURCE_DIR "/src/qml/pages/personalization/PersonalizationPage.qml"));
        QVERIFY(landing.open(QIODevice::ReadOnly));
        QVERIFY(landing.readAll().contains("target: \"personalization/desktop\""));
        QFile search(QStringLiteral(SOURCE_DIR "/data/search/personalization.json"));
        QVERIFY(search.open(QIODevice::ReadOnly));
        QStringList ids;
        const QJsonArray entries = QJsonDocument::fromJson(search.readAll()).object().value(QStringLiteral("entries")).toArray();
        for (const QJsonValue &v : entries)
            ids << v.toObject().value(QStringLiteral("id")).toString();
        for (const char *id : {"personalization/desktop#plasma", "personalization/desktop#hyprland", "personalization/desktop#remove-hyprland",
                               "personalization/desktop#plasma-standard", "personalization/desktop#remove-plasma-standard",
                               "personalization/desktop#gnome", "personalization/desktop#remove-gnome"})
            QVERIFY2(ids.contains(QLatin1String(id)), id);
        // the page itself is in the index from the layout; its words are synonyms
        QVERIFY(!ids.contains(QLatin1String("personalization/desktop")));
        QFile synonyms(QStringLiteral(SOURCE_DIR "/data/search/synonyms.json"));
        QVERIFY(synonyms.open(QIODevice::ReadOnly));
        QString terms;
        const QJsonArray pages = QJsonDocument::fromJson(synonyms.readAll()).object().value(QStringLiteral("targets")).toArray();
        for (const QJsonValue &v : pages)
            if (v.toObject().value(QStringLiteral("id")).toString() == QLatin1String("personalization/desktop"))
                terms = QString::fromUtf8(QJsonDocument(v.toObject()).toJson());
        for (const char *word : {"hyprland", "kde", "session", "bureau", "changer de bureau"})
            QVERIFY2(terms.contains(QString::fromUtf8(word)), word);
    }

    // --- the saved passwords come along ----------------------------------
    // Owner's PC, Beta 2: after a switch, KDE's raw "KDE has requested to
    // open the wallet" window. The automatic sign-in of a switch has no
    // password to open the wallet with; the page now asks for it inline,
    // Settings checks it and leaves the wallet's key (never the password)
    // for the new desktop.
    void switchingNowBringsTheSavedPasswords()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        QVERIFY(!d->walletAsks());
        QList<QByteArray> kept;
        d->setWallet(makeWallet(), fakeChkpwd(), [&kept](const QByteArray &key, std::function<void(bool)> done) {
            kept << QByteArray(key.constData(), key.size());
            QTimer::singleShot(0, [done] { done(true); });
        });
        QVERIFY(d->walletAsks());
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QSignalSpy ready(d.get(), &DesktopEnvironment::readyToLeave);
        // no password: nothing is armed
        QVERIFY(!d->switchNow(QStringLiteral("hyprland")));
        QCOMPARE(done.count(), 1);
        QCOMPARE(done.last().at(4).toString(), QStringLiteral("wallet-password"));
        // a wrong one: nothing is armed, nothing is kept
        QVERIFY(d->switchNow(QStringLiteral("hyprland"), QStringLiteral("wrong")));
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(done.last().at(4).toString(), QStringLiteral("wallet-wrong"));
        QCOMPARE(d->busy(), QString());
        QVERIFY(calls().isEmpty());
        QVERIFY(kept.isEmpty());
        // the right one: the key pam_kwallet would make goes to the keeper,
        // then the switch goes on as before
        QVERIFY(d->switchNow(QStringLiteral("hyprland"), QStringLiteral("right")));
        QVERIFY(ready.wait(10000));
        QCOMPARE(kept.size(), 1);
        QCOMPARE(kept.first(), WalletHandoff::deriveKey("right", QByteArray(56, 's')));
        QCOMPARE(calls(), QStringList{QStringLiteral("switch hyprland 5")});
        d->leave();
    }

    // --- a switch right now ------------------------------------------------
    void switchingNowWritesTheAppsArmsOneSignInAndLeaves()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        QVERIFY(d->canSwitchNow());
        QSignalSpy ready(d.get(), &DesktopEnvironment::readyToLeave);
        QVERIFY(d->switchNow(QStringLiteral("hyprland")));
        QCOMPARE(d->busy(), QStringLiteral("preparing"));
        QVERIFY(ready.wait());
        // the helper armed one sign-in for this session
        QCOMPARE(calls(), QStringList{QStringLiteral("switch hyprland 5")});
        // the apps, for Hyprland, read once by desktop-restore
        const QByteArray list = restoreWritten();
        QVERIFY(list.contains("\nto=hyprland\n"));
        QVERIFY(list.contains("\napp=org.kde.kate\n"));
        QVERIFY(!list.contains("bad/id"));
        // Settings once, last: it opens again on the Desktop environment page
        QCOMPARE(list.count("app=org.raye.settings"), 1);
        QVERIFY(list.endsWith("app=org.raye.settings\n"));
        QVERIFY(m_left.isEmpty());
        // the page plays its transition, then leaves
        d->leave();
        QCOMPARE(m_left, QStringList{QStringLiteral("plasma")});
        QCOMPARE(d->busy(), QStringLiteral("leaving"));
        QCOMPARE(d->next(), QStringLiteral("hyprland"));
    }

    // the list desktop-restore reads, in the words it reads
    void theRestoreListIsWhatTheRestoreHelperReads()
    {
        const QByteArray list = DesktopEnvironment::restoreList(QStringLiteral("plasma"), 1700000000,
                                                                {QStringLiteral("org.kde.dolphin"), QStringLiteral("org.kde.dolphin"),
                                                                 QStringLiteral("../x"), QStringLiteral("firefox"),
                                                                 QStringLiteral("org.kde.plasma-welcome"), QStringLiteral("raye-first-run")});
        QCOMPARE(list.count("\napp="), 3);
        // the welcome of a desktop greets that desktop only
        QVERIFY(!list.contains("welcome"));
        QVERIFY(!list.contains("first-run"));
        QVERIFY(list.contains("\nto=plasma\nat=1700000000\n"));
        QFile helper(QStringLiteral(SOURCE_DIR "/data/libexec/desktop-restore"));
        QVERIFY(helper.open(QIODevice::ReadOnly));
        const QByteArray script = helper.readAll();
        for (const char *word : {"value to", "value at", "s/^app=//p", "/raye/desktop-switch"})
            QVERIFY2(script.contains(word), word);
        QVERIFY(DesktopEnvironment::restoreFile().endsWith(QLatin1String("/raye/desktop-switch")));
    }

    void anAppThatStaysOpenTakesTheSwitchBack()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        QSignalSpy ready(d.get(), &DesktopEnvironment::readyToLeave);
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QVERIFY(d->switchNow(QStringLiteral("hyprland")));
        QVERIFY(ready.wait());
        d->leave();
        // the session is still here (an app asked to save): taken back
        QVERIFY(done.wait(25000));
        QCOMPARE(done.last().at(0).toString(), QStringLiteral("switch-now"));
        QVERIFY(!done.last().at(2).toBool());
        QCOMPARE(done.last().at(4).toString(), QStringLiteral("still-open"));
        QTRY_COMPARE(calls(), QStringList({QStringLiteral("switch hyprland 5"), QStringLiteral("cancel")}));
        QVERIFY(!QFile::exists(DesktopEnvironment::restoreFile()));
        QCOMPARE(d->busy(), QString());
    }

    void aPCThatCannotSwitchRightAwaySetsTheNextSignIn()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        writeHelper(6);
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        QSignalSpy unavailable(d.get(), &DesktopEnvironment::switchNowUnavailable);
        QSignalSpy ready(d.get(), &DesktopEnvironment::readyToLeave);
        QVERIFY(d->switchNow(QStringLiteral("hyprland")));
        QVERIFY(unavailable.wait());
        QVERIFY(ready.isEmpty());
        QVERIFY(m_left.isEmpty());
        QVERIFY(!QFile::exists(DesktopEnvironment::restoreFile()));
        // then the next sign-in, as Settings did before (set)
        QTRY_COMPARE(calls(), QStringList({QStringLiteral("switch hyprland 5"), QStringLiteral("set hyprland")}));
    }

    void aClosedPasswordBoxOrNoSessionSwitchesNothingNow()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        auto noSession = make(QStringLiteral("KDE"), QString());
        QVERIFY(!noSession->switchNow(QStringLiteral("hyprland")));
        auto other = make(QStringLiteral("GNOME"), QStringLiteral("5"));
        QVERIFY(!other->canSwitchNow());
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        // the desktop in use is not a switch
        QVERIFY(!d->switchNow(QStringLiteral("plasma")));
        writeHelper(126);
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QVERIFY(d->switchNow(QStringLiteral("hyprland")));
        QVERIFY(done.wait());
        QVERIFY(done.first().at(3).toBool());
        QVERIFY(m_left.isEmpty());
        QVERIFY(!QFile::exists(DesktopEnvironment::restoreFile()));
    }

    void installingCanSwitchRightAfter()
    {
        touch(QStringLiteral("plasma.desktop"));
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        QSignalSpy ready(d.get(), &DesktopEnvironment::readyToLeave);
        QVERIFY(d->install(QStringLiteral("hyprland"), true));
        QVERIFY(ready.wait());
        QCOMPARE(m_packageCalls, QStringList{QStringLiteral("install raye-hyprland")});
        QCOMPARE(calls(), QStringList{QStringLiteral("switch hyprland 5")});
    }

    void hyprlandWindowsAreNamedByTheirApps()
    {
        const QList<QPair<QString, QString>> apps{{QStringLiteral("org.kde.dolphin"), QString()},
                                                  {QStringLiteral("firefox_firefox"), QStringLiteral("firefox")},
                                                  {QStringLiteral("org.kde.kate"), QStringLiteral("kate")},
                                                  {QStringLiteral("code"), QString()}};
        QCOMPARE(DesktopEnvironment::desktopIdForClass(QStringLiteral("org.kde.dolphin"), apps), QStringLiteral("org.kde.dolphin"));
        QCOMPARE(DesktopEnvironment::desktopIdForClass(QStringLiteral("firefox"), apps), QStringLiteral("firefox_firefox"));
        QCOMPARE(DesktopEnvironment::desktopIdForClass(QStringLiteral("Code"), apps), QStringLiteral("code"));
        QCOMPARE(DesktopEnvironment::desktopIdForClass(QStringLiteral("dolphin"), apps), QStringLiteral("org.kde.dolphin"));
        QCOMPARE(DesktopEnvironment::desktopIdForClass(QStringLiteral("nothing"), apps), QString());
        QCOMPARE(DesktopEnvironment::desktopIdForClass(QString(), apps), QString());
    }

    void kwinsScriptHandsTheAppsToSettings()
    {
        const QByteArray script = DesktopEnvironment::kwinListScript();
        for (const char *word : {"workspace.windowList()", "desktopFileName", "skipTaskbar", "normalWindow",
                                 "callDBus(\"org.raye.settings.DesktopSwitch\", \"/DesktopSwitch\", \"org.raye.settings.DesktopSwitch\", \"apps\""})
            QVERIFY2(script.contains(word), word);
        touch(QStringLiteral("plasma.desktop"));
        auto d = make(QStringLiteral("KDE"));
        // what the lister gives: Settings itself left out, names shown
        d->refreshOpenApps();
        QTRY_COMPARE(d->openApps(), QStringList{QStringLiteral("Kate")});
    }

    void thePageSaysWhatSwitchingDoesAndSwitchesWithoutADialog()
    {
        touch(QStringLiteral("plasma.desktop"));
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        qmlWarnings.clear();
        qInstallMessageHandler(collect);
        auto view = std::make_unique<QQuickView>();
        view->engine()->rootContext()->setContextObject(new KLocalizedContext(view->engine()));
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->resize(1120, 900);
        view->setInitialProperties({{QStringLiteral("desktops"), QVariant::fromValue(d.get())}});
        view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/personalization/DesktopEnvironmentPage.qml")));
        QCOMPARE(view->status(), QQuickView::Ready);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
        QTest::qWait(100);
        QQuickItem *root = view->rootObject();
        QQuickItem *plasma = named(root, QStringLiteral("plasmaCard"));
        QQuickItem *hyprland = named(root, QStringLiteral("hyprlandCard"));
        QVERIFY(plasma && hyprland);
        QVERIFY(plasma->property("checked").toBool());
        QCOMPARE(plasma->property("stateText").toString(), QStringLiteral("In use"));
        QVERIFY(hyprland->property("stateText").toString().startsWith(QLatin1String("Not installed")));
        QVERIFY(!named(root, QStringLiteral("switchPanel"))->isVisible());
        QVERIFY(!named(root, QStringLiteral("removeHyprland"))->isVisible());
        // no Hyprland on this PC: nothing to open or read about
        QVERIFY(!named(root, QStringLiteral("hyprlandSettings"))->isVisible());
        QVERIFY(!named(root, QStringLiteral("hyprlandGuide"))->isVisible());

        // picking Hyprland only shows, on the page, what a switch does
        QMetaObject::invokeMethod(hyprland, "click");
        QTest::qWait(100);
        QVERIFY(hyprland->property("checked").toBool());
        QVERIFY(named(root, QStringLiteral("switchPanel"))->isVisible());
        QCOMPARE(named(root, QStringLiteral("saveNote"))->property("text").toString(),
                 QStringLiteral("Open apps close and open again on Hyprland. Save your work first."));
        QTRY_COMPARE(named(root, QStringLiteral("openAppsLine"))->property("text").toString(), QStringLiteral("1 app is open: Kate"));
        QVERIFY(named(root, QStringLiteral("downloadLine"))->isVisible());
        QQuickItem *now = named(root, QStringLiteral("switchNowButton"));
        QCOMPARE(now->property("text").toString(), QStringLiteral("Install and switch now"));
        QVERIFY(calls().isEmpty());
        QVERIFY(m_packageCalls.isEmpty());

        // one press: installed, armed, the transition plays, the session is left
        QSignalSpy ready(d.get(), &DesktopEnvironment::readyToLeave);
        QMetaObject::invokeMethod(now, "click");
        QVERIFY(ready.wait());
        QObject *transition = root->findChild<QObject *>(QStringLiteral("switchTransition"));
        QVERIFY(transition);
        QTRY_VERIFY(transition->property("visible").toBool());
        QCOMPARE(transition->property("title").toString(), QStringLiteral("Switching to Hyprland…"));
        // Owner's Dell, 2026-11-21: the transition did not cover the screen.
        // One window per screen, on the compositor's overlay layer, anchored
        // to the four edges (the compositor sizes it to the whole screen,
        // over the taskbar), in the colour Hyprland starts with.
        const QList<QQuickWindow *> overlays = transition->findChildren<QQuickWindow *>(QStringLiteral("switchOverlay"));
        QCOMPARE(overlays.size(), QGuiApplication::screens().size());
        for (QQuickWindow *w : overlays) {
            QTRY_VERIFY(w->isVisible());
            auto *layer = LayerShellQt::Window::get(w);
            QCOMPARE(layer->layer(), LayerShellQt::Window::LayerOverlay);
            QCOMPARE(layer->anchors(), LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop
                                                                     | LayerShellQt::Window::AnchorBottom
                                                                     | LayerShellQt::Window::AnchorLeft
                                                                     | LayerShellQt::Window::AnchorRight));
            QCOMPARE(layer->exclusionZone(), -1);
            QCOMPARE(w->screen(), QGuiApplication::screens().at(overlays.indexOf(w)));
            QCOMPARE(w->size(), w->screen()->size());
        }
        QCOMPARE(transition->property("backdropColor").value<QColor>(), QColor(QStringLiteral("#0e0a17")));
        QTRY_COMPARE_WITH_TIMEOUT(m_left, QStringList{QStringLiteral("plasma")}, 5000);
        QCOMPARE(calls(), QStringList{QStringLiteral("switch hyprland 5")});
        QVERIFY(root->findChildren<QObject *>(QStringLiteral("installDialog")).isEmpty());
        qInstallMessageHandler(nullptr);
        QVERIFY2(qmlWarnings.isEmpty(), qPrintable(qmlWarnings.join(QLatin1Char('\n'))));
    }

    void thePageAsksThePasswordInlineWhenAWalletComesAlong()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        QList<QByteArray> kept;
        d->setWallet(makeWallet(), fakeChkpwd(), [&kept](const QByteArray &key, std::function<void(bool)> done) {
            kept << QByteArray(key.constData(), key.size());
            QTimer::singleShot(0, [done] { done(true); });
        });
        auto view = std::make_unique<QQuickView>();
        view->engine()->rootContext()->setContextObject(new KLocalizedContext(view->engine()));
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->resize(1120, 900);
        view->setInitialProperties({{QStringLiteral("desktops"), QVariant::fromValue(d.get())}});
        view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/personalization/DesktopEnvironmentPage.qml")));
        QCOMPARE(view->status(), QQuickView::Ready);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
        QQuickItem *root = view->rootObject();
        QMetaObject::invokeMethod(named(root, QStringLiteral("hyprlandCard")), "click");
        QTest::qWait(50);
        // on the page, no window: what it is for, and the field
        QVERIFY(named(root, QStringLiteral("walletBox"))->isVisible());
        QVERIFY(named(root, QStringLiteral("walletLine"))->property("text").toString().contains(QLatin1String("saved passwords")));
        QQuickItem *field = named(root, QStringLiteral("walletPassword"));
        QQuickItem *now = named(root, QStringLiteral("switchNowButton"));
        // nothing typed: said on the page, nothing armed
        QMetaObject::invokeMethod(now, "click");
        QTest::qWait(50);
        QQuickItem *error = named(root, QStringLiteral("walletError"));
        QVERIFY(error->isVisible());
        QCOMPARE(error->property("text").toString(), QStringLiteral("Type your password first."));
        QVERIFY(calls().isEmpty());
        // a wrong password: said on the page, the field is emptied
        field->setProperty("text", QStringLiteral("wrong"));
        QMetaObject::invokeMethod(now, "click");
        QTRY_COMPARE(error->property("text").toString(), QStringLiteral("That password isn't right. Try again."));
        QCOMPARE(field->property("text").toString(), QString());
        QVERIFY(calls().isEmpty());
        // the right one: the key is kept, the switch goes on
        QSignalSpy ready(d.get(), &DesktopEnvironment::readyToLeave);
        field->setProperty("text", QStringLiteral("right"));
        QMetaObject::invokeMethod(now, "click");
        QVERIFY(ready.wait(10000));
        QCOMPARE(kept.size(), 1);
        QVERIFY(!error->isVisible());
        QTRY_COMPARE_WITH_TIMEOUT(m_left, QStringList{QStringLiteral("plasma")}, 5000);
    }

    void laterSetsTheNextSignInAndOffersToSignOut()
    {
        touch(QStringLiteral("plasma.desktop"));
        touch(QStringLiteral("raye-hyprland.desktop"));
        auto d = make(QStringLiteral("KDE"), QStringLiteral("5"));
        qmlWarnings.clear();
        qInstallMessageHandler(collect);
        auto view = std::make_unique<QQuickView>();
        view->engine()->rootContext()->setContextObject(new KLocalizedContext(view->engine()));
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->resize(1120, 900);
        view->setInitialProperties({{QStringLiteral("desktops"), QVariant::fromValue(d.get())}});
        view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/personalization/DesktopEnvironmentPage.qml")));
        QCOMPARE(view->status(), QQuickView::Ready);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
        QQuickItem *root = view->rootObject();
        QQuickItem *plasma = named(root, QStringLiteral("plasmaCard"));
        QQuickItem *hyprland = named(root, QStringLiteral("hyprlandCard"));
        QVERIFY(named(root, QStringLiteral("removeHyprland"))->isVisible());
        QVERIFY(named(root, QStringLiteral("removeHyprland"))->isEnabled());
        QVERIFY(named(root, QStringLiteral("hyprlandSettings"))->isVisible());
        QVERIFY(named(root, QStringLiteral("hyprlandGuide"))->isVisible());
        QMetaObject::invokeMethod(hyprland, "click");
        QTest::qWait(50);
        QCOMPARE(named(root, QStringLiteral("switchNowButton"))->property("text").toString(), QStringLiteral("Switch to Hyprland now"));
        QSignalSpy done(d.get(), &DesktopEnvironment::finished);
        QMetaObject::invokeMethod(named(root, QStringLiteral("switchLaterButton")), "click");
        QVERIFY(done.wait());
        QTest::qWait(50);
        QCOMPARE(hyprland->property("stateText").toString(), QStringLiteral("Opens the next time you sign in"));
        QCOMPARE(plasma->property("stateText").toString(), QStringLiteral("In use until you sign out"));
        QQuickItem *bar = named(root, QStringLiteral("signOutBar"));
        QVERIFY(bar->property("open").toBool());
        QVERIFY(bar->property("message").toString().contains(QLatin1String("Hyprland")));
        QVERIFY(!named(root, QStringLiteral("removeHyprland"))->isEnabled());
        QVERIFY(m_left.isEmpty());
        QMetaObject::invokeMethod(named(root, QStringLiteral("signOutLater")), "click");
        QTest::qWait(50);
        QVERIFY(!bar->property("open").toBool());
        // back to Plasma for the next sign-in: no sign-out needed
        QMetaObject::invokeMethod(plasma, "click");
        QTest::qWait(50);
        QVERIFY(named(root, QStringLiteral("switchPanel"))->isVisible());
        QVERIFY(!named(root, QStringLiteral("switchNowButton"))->isVisible());
        QQuickItem *keep = named(root, QStringLiteral("switchLaterButton"));
        QCOMPARE(keep->property("text").toString(), QStringLiteral("Keep KDE Plasma"));
        QMetaObject::invokeMethod(keep, "click");
        QVERIFY(done.wait());
        QTest::qWait(50);
        QCOMPARE(plasma->property("stateText").toString(), QStringLiteral("In use"));
        QVERIFY(!named(root, QStringLiteral("switchPanel"))->isVisible());
        QVERIFY(named(root, QStringLiteral("removeHyprland"))->isEnabled());
        QCOMPARE(calls(), QStringList({QStringLiteral("set hyprland"), QStringLiteral("set plasma")}));
        qInstallMessageHandler(nullptr);
        QVERIFY2(qmlWarnings.isEmpty(), qPrintable(qmlWarnings.join(QLatin1Char('\n'))));
    }
};

QTEST_MAIN(TestDesktopEnvironment)
#include "test_desktopenvironment.moc"
