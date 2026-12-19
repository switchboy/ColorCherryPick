#include <QtTest>

#include <QFile>
#include <QTemporaryDir>

#include "app/ConfirmedModels.h"

using namespace ccp;

class TstConfirmedModels : public QObject {
    Q_OBJECT
private slots:
    void aMissingFileMeansNothingConfirmed() {
        QTemporaryDir d;
        QVERIFY(loadConfirmedModels(d.filePath("none.json")).empty());
    }
    void whatWasSavedIsLoadedAgain() {
        QTemporaryDir d;
        const QString f = d.filePath("sub/confirmed.json"); // the folder does not exist yet
        QVERIFY(saveConfirmedModels(f, {0x00B7, 0x00AC}));
        QCOMPARE(loadConfirmedModels(f), (std::set<int>{0x00B7, 0x00AC}));
    }
    void hugeNumbersAreIgnoredNotUndefinedBehaviour() {
        QTemporaryDir d;
        const QString f = d.filePath("c.json");
        QFile file(f);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"version\":1,\"pids\":[1e300,-1e300,2.5,183]}");
        file.close();
        QCOMPARE(loadConfirmedModels(f), (std::set<int>{183}));
    }
    void garbageIsIgnoredNotFatal() {
        QTemporaryDir d;
        const QString f = d.filePath("c.json");
        QFile file(f);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"version\":1,\"pids\":[183,\"x\",-5,70000,null,172]}");
        file.close();
        QCOMPARE(loadConfirmedModels(f), (std::set<int>{183, 172}));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not json");
        file.close();
        QVERIFY(loadConfirmedModels(f).empty());
    }
};

QTEST_APPLESS_MAIN(TstConfirmedModels)
#include "tst_confirmed_models.moc"
