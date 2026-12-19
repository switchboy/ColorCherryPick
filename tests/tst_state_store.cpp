#include <QtTest>

#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>

#include "app/StateStore.h"

using namespace ccp;

class TstStateStore : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    QString path(const char *name = "last-applied.json") const { return m_dir.filePath(name); }

    static proto::Effect effect() {
        proto::Effect e;
        e.mode = proto::Mode::Ripples;
        e.color = {1, 2, 3};
        e.rainbow = true;
        e.speed = proto::Speed::Fast;
        e.brightness = proto::Brightness::High;
        return e;
    }
    static FrameRequest frame() {
        FrameRequest f;
        f.frame[14] = {255, 0, 0};
        f.frame[125] = {0, 0, 9};
        f.brightness = proto::Brightness::Low;
        return f;
    }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }
    void init() { QDir(m_dir.path()).removeRecursively(); QDir().mkpath(m_dir.path()); }

    void anOversizedFileIsIgnoredNotReadWhole() {
        QFile f(path());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"version\":1,\"lastKind\":\"effect\",\"pad\":\"");
        f.write(QByteArray(3 * 1024 * 1024, 'a'));
        f.write("\"}");
        f.close();
        const SavedState s = StateStore(path()).load();
        QVERIFY(!s.effect.has_value());
        QVERIFY(!s.frame.has_value());
    }
    void aPictureWhoseEverySlotIsRejectedIsNotARestorablePicture() {
        QFile f(path());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"version\":1,\"lastKind\":\"perkey\",\"perKey\":{\"brightness\":3,\"slots\":{\"999\":\"#ff0000\",\"x\":\"#00ff00\",\"5\":\"nonsense\"}}}");
        f.close();
        const SavedState s = StateStore(path()).load();
        QVERIFY(!s.frame.has_value());
        QVERIFY(s.lastKind.isEmpty());
    }
    void anAllDarkPictureTheUserAppliedIsStillRestored() {
        FrameRequest dark; // "Clear all keys", then Apply
        dark.brightness = proto::Brightness::High;
        QVERIFY(StateStore(path()).saveFrame(dark));
        const SavedState s = StateStore(path()).load();
        QVERIFY(s.frame.has_value());
    }
    void missingFileGivesNothing() {
        const SavedState s = StateStore(path()).load();
        QVERIFY(!s.effect.has_value());
        QVERIFY(!s.frame.has_value());
        QVERIFY(s.lastKind.isEmpty());
    }
    void effectRoundTrips() {
        StateStore store(path());
        QVERIFY(store.saveEffect(effect()));
        const SavedState s = StateStore(path()).load();
        QVERIFY(s.effect.has_value());
        QCOMPARE(s.effect->mode, proto::Mode::Ripples);
        QCOMPARE(s.effect->color, (Rgb{1, 2, 3}));
        QVERIFY(s.effect->rainbow);
        QCOMPARE(s.effect->speed, proto::Speed::Fast);
        QCOMPARE(s.effect->brightness, proto::Brightness::High);
        QCOMPARE(s.lastKind, QString("effect"));
    }
    void frameRoundTrips() {
        StateStore store(path());
        QVERIFY(store.saveFrame(frame()));
        const SavedState s = StateStore(path()).load();
        QVERIFY(s.frame.has_value());
        QCOMPARE(s.frame->frame[14], (Rgb{255, 0, 0}));
        QCOMPARE(s.frame->frame[125], (Rgb{0, 0, 9}));
        QCOMPARE(s.frame->frame[0], (Rgb{}));
        QCOMPARE(s.frame->brightness, proto::Brightness::Low);
        QCOMPARE(s.lastKind, QString("perkey"));
    }
    void savingOneKindKeepsTheOther() {
        StateStore store(path());
        QVERIFY(store.saveEffect(effect()));
        QVERIFY(store.saveFrame(frame()));
        const SavedState s = StateStore(path()).load();
        QVERIFY(s.effect.has_value());
        QVERIFY(s.frame.has_value());
        QCOMPARE(s.lastKind, QString("perkey")); // the latest one wins
        QVERIFY(store.saveEffect(effect()));
        QCOMPARE(StateStore(path()).load().lastKind, QString("effect"));
        QVERIFY(StateStore(path()).load().frame.has_value());
    }
    void aDamagedFileIsIgnoredNotFatal() {
        QFile f(path());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ this is not json");
        f.close();
        const SavedState s = StateStore(path()).load();
        QVERIFY(!s.effect.has_value() && !s.frame.has_value());
        // and saving afterwards repairs it
        QVERIFY(StateStore(path()).saveEffect(effect()));
        QVERIFY(StateStore(path()).load().effect.has_value());
    }
    void aNewerFormatIsIgnored() {
        QFile f(path());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"version\": 99, \"effect\": {\"mode\": 3}}");
        f.close();
        QVERIFY(!StateStore(path()).load().effect.has_value());
    }
    void nonsenseValuesAreDroppedOrClamped() {
        QFile f(path());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"version\":1,\"lastKind\":\"effect\","
                "\"effect\":{\"mode\":8,\"color\":\"#00ff00\",\"speed\":2,\"brightness\":3,\"rainbow\":false},"
                "\"perKey\":{\"brightness\":99,\"slots\":{\"14\":\"#ff0000\",\"126\":\"#00ff00\","
                "\"-1\":\"#0000ff\",\"x\":\"#111111\",\"15\":\"zzz\"}}}");
        f.close();
        const SavedState s = StateStore(path()).load();
        QVERIFY(!s.effect.has_value());                    // mode 8 (Custom) is not a selectable effect
        QVERIFY(s.frame.has_value());
        QCOMPARE(s.frame->brightness, proto::Brightness::Full); // clamped
        QCOMPARE(s.frame->frame[14], (Rgb{255, 0, 0}));         // the valid slot survived
        int lit = 0;
        for (const Rgb &c : s.frame->frame) lit += (c == Rgb{}) ? 0 : 1;
        QCOMPARE(lit, 1);                                       // out of range, malformed ones dropped
    }
    void theFolderIsCreatedWhenMissing() {
        const QString nested = m_dir.filePath("a/b/state.json");
        QVERIFY(StateStore(nested).saveEffect(effect()));
        QVERIFY(QFile::exists(nested));
    }
    void aFailedSaveReportsFalseAndDoesNotThrow() {
        QVERIFY(!StateStore("/proc/nope/state.json").saveEffect(effect()));
    }
    void theFileIsPlainReadableJson() {
        StateStore store(path());
        QVERIFY(store.saveEffect(effect()));
        QFile f(path());
        QVERIFY(f.open(QIODevice::ReadOnly));
        const auto doc = QJsonDocument::fromJson(f.readAll());
        QVERIFY(doc.isObject());
        QCOMPARE(doc.object().value("version").toInt(), 1);
        QCOMPARE(doc.object().value("effect").toObject().value("color").toString(), QString("#010203"));
    }
};

QTEST_MAIN(TstStateStore)
#include "tst_state_store.moc"
