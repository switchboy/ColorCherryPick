#include <QtTest>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <sys/stat.h>

#include "app/ModelFiles.h"
#include "core/Models.h"

using namespace ccp;

class TstModelFiles : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    void write(const QString &name, const QByteArray &content) {
        QFile f(m_dir.filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(content);
    }

private slots:
    void init() {
        QVERIFY(m_dir.isValid());
        for (const QString &f : QDir(m_dir.path()).entryList(QDir::Files)) QFile::remove(m_dir.filePath(f));
        clearCustomModels();
    }
    void cleanup() { clearCustomModels(); }

    void aMissingFolderIsNotAProblem() {
        const ModelFilesReport r = loadModelFiles(m_dir.filePath("nope"));
        QCOMPARE(r.files, 0);
        QVERIFY(r.problems.isEmpty());
    }
    void aValidFileAddsModels() {
        write("mine.json", "{\"version\":1,\"models\":[\n"
            "            {\"pid\":\"0x1234\",\"name\":\"Board A\",\"layout\":\"tkl\"}, \n"
            "            {\"pid\":\"4321\",\"name\":\"Board B\"},\n"
            "            {\"pid\":43981,\"name\":\"Board C\",\"layout\":\"full\",\"comment\":\"unknown fields are ignored\"}]}");
        const ModelFilesReport r = loadModelFiles(m_dir.path());
        QVERIFY2(r.problems.isEmpty(), qPrintable(r.problems.join("; ")));
        QCOMPARE(r.accepted, 3);
        QCOMPARE(std::string(findModel(0x1234)->name), std::string("Board A"));
        QVERIFY(findModel(0x4321));
        QVERIFY(findModel(0xABCD));
    }
    void notJsonIsSkippedWithAMessage() {
        write("bad.json", "{ this is not json");
        const ModelFilesReport r = loadModelFiles(m_dir.path());
        QCOMPARE(r.problems.size(), 1);
        QVERIFY(r.problems[0].contains("bad.json"));
        QCOMPARE(r.accepted, 0);
    }
    void aWrongVersionIsSkipped() {
        write("v2.json", "{\"version\":2,\"models\":[{\"pid\":\"1234\",\"name\":\"X\"}]}");
        QCOMPARE(loadModelFiles(m_dir.path()).accepted, 0);
        QVERIFY(findModel(0x1234) == nullptr);
    }
    void aBadEntryIsSkippedAloneAndTheRestStillLoads() {
        write("mixed.json", "{\"version\":1,\"models\":[\n"
            "            {\"pid\":\"zzzz\",\"name\":\"bad pid\"},\n"
            "            {\"pid\":\"1234\",\"name\":5},\n"
            "            {\"pid\":\"00e0\",\"name\":\"service mode\"},\n"
            "            {\"pid\":\"2345\",\"name\":\"good\"}]}");
        const ModelFilesReport r = loadModelFiles(m_dir.path());
        QCOMPARE(r.problems.size(), 3);
        QCOMPARE(r.accepted, 1);
        QVERIFY(findModel(0x2345));
        QVERIFY(findModel(0x00E0) == nullptr);
    }
    void packetsAndStatusFieldsHaveNowhereToGo() {
        write("sneaky.json", "{\"version\":1,\"models\":[{\"pid\":\"1234\",\"name\":\"X\",\"status\":\"verified\",\n"
            "            \"packets\":[\"04 00 01 02\"],\"protocol\":\"legacy\"}]}");
        const ModelFilesReport r = loadModelFiles(m_dir.path());
        QCOMPARE(r.accepted, 1);
        const ModelInfo *m = findModel(0x1234);
        QCOMPARE(m->status, ModelStatus::Probable); // "verified" in the file is ignored
        QCOMPARE(m->protocol, Protocol::Standard);
    }
    void aHugeNumberIsRejectedNotUndefinedBehaviour() {
        write("huge.json", "{\"version\":1,\"models\":[{\"pid\":1e300,\"name\":\"x\"},{\"pid\":-1e300,\"name\":\"y\"},"
                           "{\"pid\":4.5,\"name\":\"z\"},{\"pid\":1234,\"name\":\"ok\"}]}");
        const ModelFilesReport r = loadModelFiles(m_dir.path());
        QCOMPARE(r.problems.size(), 3);
        QCOMPARE(r.accepted, 1);
        QVERIFY(findModel(1234));
    }
    void aPipeNamedLikeAModelFileDoesNotHangTheLoader() {
        // A FIFO named *.json would block the loader forever if it were opened.
        const QByteArray path = m_dir.filePath("pipe.json").toLocal8Bit();
        QVERIFY(::mkfifo(path.constData(), 0600) == 0);
        const ModelFilesReport r = loadModelFiles(m_dir.path()); // returns instead of hanging
        QCOMPARE(r.files, 0);
        QCOMPARE(r.accepted, 0);
    }
    void theFileLimitCountsEveryEntryLookedAtNotOnlyTheOnesThatOpened() {
        for (int i = 0; i < kMaxModelFiles + 5; ++i) write(QString("f%1.json").arg(i, 3, 10, QChar('0')), "not json");
        const ModelFilesReport r = loadModelFiles(m_dir.path());
        QCOMPARE(r.files, kMaxModelFiles);
        QVERIFY(r.problems.size() <= kMaxModelFiles + 5); // one line per file, never more
    }
    void tooBigAFileIsSkipped() {
        QByteArray big = "{\"version\":1,\"models\":[],\"pad\":\"";
        big += QByteArray(int(kMaxModelFileBytes) + 10, 'a');
        big += "\"}";
        write("big.json", big);
        const ModelFilesReport r = loadModelFiles(m_dir.path());
        QCOMPARE(r.problems.size(), 1);
        QCOMPARE(r.files, 0);
    }
    void filesAreReadInNameOrderAndOtherExtensionsIgnored() {
        write("b.json", "{\"version\":1,\"models\":[{\"pid\":\"1234\",\"name\":\"from b\"}]}");
        write("a.json", "{\"version\":1,\"models\":[{\"pid\":\"1234\",\"name\":\"from a\"}]}");
        write("notes.txt", "ignored");
        const ModelFilesReport r = loadModelFiles(m_dir.path());
        QCOMPARE(r.files, 2);
        QCOMPARE(std::string(findModel(0x1234)->name), std::string("from a")); // first wins, the duplicate is reported
        QCOMPARE(r.problems.size(), 1);
    }
    void loadingAgainReplacesWhatWasThere() {
        write("a.json", "{\"version\":1,\"models\":[{\"pid\":\"1234\",\"name\":\"x\"}]}");
        loadModelFiles(m_dir.path());
        QFile::remove(m_dir.filePath("a.json"));
        loadModelFiles(m_dir.path());
        QVERIFY(findModel(0x1234) == nullptr);
    }
};

QTEST_APPLESS_MAIN(TstModelFiles)
#include "tst_model_files.moc"
