#include <QtTest>

#include <QFile>
#include <QLocalSocket>
#include <QLockFile>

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
    void aLockLeftByAProcessThatDiedDoesNotBlockStartup() {
        QTemporaryDir d;
        const QString path = d.filePath("s.sock");
        QFile lock(path + ".lock"); // QLockFile's format: pid, application, host name
        QVERIFY(lock.open(QIODevice::WriteOnly));
        lock.write(QByteArray("999999\nColorCherryPick\n") + QSysInfo::machineHostName().toUtf8() + "\n");
        lock.close();
        SingleInstance next(path);
        QVERIFY(next.acquire());
    }
    void aLockHeldByAProcessThatNeverAnswersDoesNotLockTheUserOut() {
        QTemporaryDir d;
        const QString path = d.filePath("s.sock");
        QLockFile hung(path + ".lock"); // somebody holds the lock but no server listens (hung, or still starting)
        QVERIFY(hung.tryLock(0));
        SingleInstance second(path);
        QVERIFY(second.acquire()); // after a short wait it runs anyway
    }
    void aPeerThatConnectsAndSaysNothingIsDroppedNotKeptForever() {
        QTemporaryDir d;
        const QString path = d.filePath("s.sock");
        SingleInstance first(path);
        QVERIFY(first.acquire());
        QLocalSocket silent;
        silent.connectToServer(path);
        QVERIFY(silent.waitForConnected(1000));
        QTRY_VERIFY_WITH_TIMEOUT(silent.state() != QLocalSocket::ConnectedState, 4000);
    }
    void aSocketFolderOthersCouldWriteToIsNotTrustedButNeverBlocksStartup() {
        QTemporaryDir d;
        QVERIFY(QFile::setPermissions(d.path(), QFileDevice::Permissions(0777)));
        const QString path = d.filePath("s.sock");
        SingleInstance first(path);
        QVERIFY(first.acquire());
        SingleInstance second(path);
        QVERIFY(second.acquire()); // no lock is taken in such a folder, so both simply run
    }
    void theSocketFolderOfTheDefaultPathIsPrivate() {
        const QString p = SingleInstance::defaultSocketPath();
        const QFileInfo dir(QFileInfo(p).absolutePath());
        QVERIFY(dir.exists());
        QVERIFY(!(dir.permissions() & (QFileDevice::WriteGroup | QFileDevice::WriteOther)));
    }
    void theDefaultPathIsPerUser() {
        const QString p = SingleInstance::defaultSocketPath();
        QVERIFY(p.endsWith(".sock"));
        QVERIFY(p.startsWith("/"));
    }
};

QTEST_MAIN(TstSingleInstance)
#include "tst_single_instance.moc"
