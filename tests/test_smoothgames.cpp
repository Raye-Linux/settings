// SPDX-License-Identifier: GPL-3.0-or-later
// The one switch for variable refresh rate and tearing in full-screen games.
#include "backends/smoothgames.h"

#include <KScreen/Config>
#include <KScreen/Output>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using KScreen::Output;

namespace
{
KScreen::OutputPtr screen(int id, bool vrr, Output::VrrPolicy policy = Output::VrrPolicy::Automatic)
{
    auto o = KScreen::OutputPtr::create();
    o->setId(id);
    o->setName(QStringLiteral("DP-%1").arg(id));
    o->setConnected(true);
    o->setEnabled(true);
    o->setCapabilities(vrr ? Output::Capabilities(Output::Capability::Vrr) : Output::Capabilities());
    o->setVrrPolicy(policy);
    return o;
}

KScreen::ConfigPtr config(const QList<KScreen::OutputPtr> &screens)
{
    auto c = KScreen::ConfigPtr::create();
    KScreen::OutputList list;
    for (const auto &o : screens)
        list.insert(o->id(), o);
    c->setOutputs(list);
    return c;
}
}

class TestSmoothGames : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString kwinrc(const char *name) const { return m_dir.filePath(QLatin1String(name)); }
    static QByteArray read(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private Q_SLOTS:
    void onIsWhatPlasmaDoesByItself()
    {
        SmoothGames s(config({screen(1, true), screen(2, false, Output::VrrPolicy::Never)}), {}, kwinrc("a"));
        QVERIFY(s.enabled());
        QVERIFY(s.screenHasVrr());
    }

    void offStopsBothOnScreensThatHaveIt()
    {
        auto capable = screen(1, true);
        auto plain = screen(2, false);
        int applied = 0;
        SmoothGames s(config({capable, plain}), [&applied](const KScreen::ConfigPtr &) { ++applied; return true; }, kwinrc("b"));
        s.setEnabled(false);
        QCOMPARE(capable->vrrPolicy(), Output::VrrPolicy::Never);
        QCOMPARE(plain->vrrPolicy(), Output::VrrPolicy::Automatic);
        QCOMPARE(applied, 1);
        QVERIFY(read(kwinrc("b")).contains("AllowTearing=false"));
        QVERIFY(!s.enabled());

        s.setEnabled(true);
        QCOMPARE(capable->vrrPolicy(), Output::VrrPolicy::Automatic);
        QVERIFY(!read(kwinrc("b")).contains("AllowTearing"));
        QVERIFY(s.enabled());
    }

    void aScreenSetToAlwaysStaysSo()
    {
        auto always = screen(1, true, Output::VrrPolicy::Always);
        QFile f(kwinrc("c"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Compositing]\nAllowTearing=false\n");
        f.close();
        SmoothGames s(config({always}), [](const KScreen::ConfigPtr &) { return true; }, kwinrc("c"));
        QVERIFY(!s.enabled());
        s.setEnabled(true);
        QCOMPARE(always->vrrPolicy(), Output::VrrPolicy::Always);
        QVERIFY(s.enabled());
    }

    void withoutSuchAScreenOnlyTearingChanges()
    {
        int applied = 0;
        SmoothGames s(config({screen(1, false)}), [&applied](const KScreen::ConfigPtr &) { ++applied; return true; }, kwinrc("d"));
        QVERIFY(!s.screenHasVrr());
        s.setEnabled(false);
        QCOMPARE(applied, 0);
        QVERIFY(!s.enabled());
    }
};

QTEST_GUILESS_MAIN(TestSmoothGames)
#include "test_smoothgames.moc"
