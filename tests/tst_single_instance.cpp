#include <QtTest>

#include <QFile>
#include <QTemporaryDir>

#include "app/SingleInstance.h"

using namespace ccp;

class TstSingleInstance : public QObject {
    Q_OBJECT
private slots:
    void theFirstInstanceIsPrimary() {
        QTemporaryDir d;
        SingleInstance a(d.filePath("s.sock"));
        QVERIFY(a.acquire());
    }
    void aSecondInstanceAsksTheFirstToComeForwardAndIsNotPrimary() {
        QTemporaryDir d;
        const QString path = d.filePath("s.sock");
        SingleInstance first(path);
        QVERIFY(first.acquire());
        QSignalSpy raised(&first, &SingleInstance::raiseRequested);
        SingleInstance second(path);
        QVERIFY(!second.acquire());
        QTRY_COMPARE(raised.count(), 1);
    }
    void aStaleSocketFileFromACrashDoesNotBlockStartup() {
        QTemporaryDir d;
        const QString path = d.filePath("s.sock");
        {
            SingleInstance gone(path);
            QVERIFY(gone.acquire());
        }
        QFile::remove(path); // may or may not be left behind; make sure something is there either way
        QFile stale(path);
        QVERIFY(stale.open(QIODevice::WriteOnly));
        stale.close();
        SingleInstance next(path);
        QVERIFY(next.acquire());
    }
    void whenThePrimaryQuitsTheNextOneBecomesPrimary() {
        QTemporaryDir d;
        const QString path = d.filePath("s.sock");
        {
            SingleInstance first(path);
            QVERIFY(first.acquire());
        }
        SingleInstance second(path);
        QVERIFY(second.acquire());
    }
    void anUnusablePathNeverBlocksTheAppFromStarting() {
        SingleInstance a("/nonexistent-dir-xyz/s.sock");
        QVERIFY(a.acquire()); // cannot lock: run anyway rather than refuse to start
    }
    void theDefaultPathIsPerUser() {
        const QString p = SingleInstance::defaultSocketPath();
        QVERIFY(p.endsWith(".sock"));
        QVERIFY(p.startsWith("/"));
    }
};

QTEST_MAIN(TstSingleInstance)
#include "tst_single_instance.moc"
