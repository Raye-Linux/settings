// SPDX-License-Identifier: GPL-3.0-or-later
// The one switch for variable refresh rate and tearing in full-screen games.
#include "backends/smoothgames.h"

#include <KScreen/Config>
#include <KScreen/Output>
#include <QFile>
#include <QSignalSpy>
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

SmoothGames::Read now(const KScreen::ConfigPtr *current)
{
    return [current](std::function<void(const KScreen::ConfigPtr &)> done) { done(*current); };
}

SmoothGames::Apply answer(bool ok, QList<KScreen::ConfigPtr> *applied = nullptr)
{
    return [ok, applied](const KScreen::ConfigPtr &c, std::function<void(bool)> done) {
        if (applied)
            applied->append(c);
        done(ok);
    };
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
        const auto c = config({screen(1, true), screen(2, false, Output::VrrPolicy::Never)});
        SmoothGames s(now(&c), answer(true), kwinrc("a"));
        QVERIFY(s.enabled());
        QVERIFY(s.screenHasVrr());
    }

    void offStopsBothOnScreensThatHaveIt()
    {
        auto capable = screen(1, true);
        auto plain = screen(2, false);
        const auto c = config({capable, plain});
        QList<KScreen::ConfigPtr> applied;
        SmoothGames s(now(&c), answer(true, &applied), kwinrc("b"));
        s.setEnabled(false);
        QCOMPARE(capable->vrrPolicy(), Output::VrrPolicy::Never);
        QCOMPARE(plain->vrrPolicy(), Output::VrrPolicy::Automatic);
        QCOMPARE(applied.size(), 1);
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
        const auto c = config({always});
        SmoothGames s(now(&c), answer(true), kwinrc("c"));
        QVERIFY(!s.enabled());
        s.setEnabled(true);
        QCOMPARE(always->vrrPolicy(), Output::VrrPolicy::Always);
        QVERIFY(s.enabled());
    }

    void withoutSuchAScreenOnlyTearingChanges()
    {
        const auto c = config({screen(1, false)});
        QList<KScreen::ConfigPtr> applied;
        SmoothGames s(now(&c), answer(true, &applied), kwinrc("d"));
        QVERIFY(!s.screenHasVrr());
        s.setEnabled(false);
        QVERIFY(applied.isEmpty());
        QVERIFY(!s.enabled());
        QVERIFY(read(kwinrc("d")).contains("AllowTearing=false"));
    }

    void aLayoutChangedSinceThePageOpenedStays()
    {
        auto current = config({screen(1, true)});
        QList<KScreen::ConfigPtr> applied;
        SmoothGames s(now(&current), answer(true, &applied), kwinrc("e"));
        // a second screen is plugged in, the first one moves
        auto moved = screen(1, true);
        moved->setPos(QPoint(1920, 0));
        current = config({moved, screen(2, false)});
        s.setEnabled(false);
        QCOMPARE(applied.size(), 1);
        QCOMPARE(applied.first(), current);
        QCOMPARE(applied.first()->outputs().size(), 2);
        QCOMPARE(moved->pos(), QPoint(1920, 0));
    }

    void aRefusedChangeIsNotShownNorSaved()
    {
        const auto c = config({screen(1, true)});
        SmoothGames s(now(&c), answer(false), kwinrc("f"));
        QSignalSpy changed(&s, &SmoothGames::changed);
        s.setEnabled(false);
        QVERIFY(!read(kwinrc("f")).contains("AllowTearing"));
        // off, then back: the card on the page follows
        QVERIFY(changed.count() >= 2);
    }
};

QTEST_GUILESS_MAIN(TestSmoothGames)
#include "test_smoothgames.moc"
