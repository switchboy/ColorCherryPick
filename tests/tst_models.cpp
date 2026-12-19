#include <QtTest>

#include <QFile>
#include <set>
#include <string>

#include "core/Models.h"

using namespace ccp;

class TstModels : public QObject {
    Q_OBJECT
private slots:
    void listsEveryRowOfUpstreamsCompatibilityTable() {
        QCOMPARE(knownModels().size(), std::size_t(24));
    }
    void pidsAreUniqueAndServicePidsNeverCollideWithThem() {
        std::set<int> pids, service;
        for (const ModelInfo &m : knownModels()) {
            QVERIFY2(pids.insert(m.pid).second, m.name);
            if (m.servicePid) QVERIFY2(service.insert(m.servicePid).second, m.name);
        }
        for (int s : service) QVERIFY(!pids.count(s));
    }
    // Only boards somebody has actually used with the new protocol are "verified": upstream's tested rows and our 00c4.
    void verifiedModelsAreExactlyTheTestedOnes() {
        std::set<int> verified;
        for (const ModelInfo &m : knownModels())
            if (m.status == ModelStatus::Verified) verified.insert(m.pid);
        QCOMPARE(verified, (std::set<int>{0x0079, 0x00C4, 0x00C5, 0x00DD, 0x00DE, 0x00DF}));
    }
    void ourKeyboardIsVerified() {
        const ModelInfo *m = findModel(0x00C4);
        QVERIFY(m);
        QCOMPARE(std::string(m->name), std::string("MX BOARD 2.0S FL RGB"));
        QCOMPARE(m->status, ModelStatus::Verified);
    }
    void untestedRgbBoardsAreProbable() {
        for (int pid : {0x0083, 0x00AC, 0x00B7, 0x00BB, 0x00C7, 0x00D3, 0x01A6})
            QCOMPARE(findModel(pid)->status, ModelStatus::Probable);
    }
    void theLegacyStreamingBoardIsNotImplementedYetButWelcomeToBeAdded() {
        const ModelInfo *m = findModel(0x00B8);
        QVERIFY(m);
        QCOMPARE(m->status, ModelStatus::NotImplemented); // not "unsupported": nothing prevents adding it
        QCOMPARE(m->protocol, Protocol::LegacyStreaming);
        const std::string note = m->note;
        QVERIFY(note.find("stream") != std::string::npos);
        QVERIFY(note.find("contribut") != std::string::npos);
        QVERIFY(!isSupported(*m)); // until a backend for its protocol exists
    }
    void everyModelNamesTheProtocolItSpeaks() {
        for (const ModelInfo &m : knownModels()) {
            if (m.status == ModelStatus::Verified || m.status == ModelStatus::Probable)
                QCOMPARE(m.protocol, Protocol::Standard); // only boards of the protocol the app implements are supported
        }
    }
    void aSupportedModelAlwaysSpeaksAProtocolTheAppImplements() {
        for (const ModelInfo &m : knownModels())
            if (isSupported(m)) QVERIFY2(isImplemented(m.protocol), m.name);
        QVERIFY(isImplemented(Protocol::Standard));
        QVERIFY(!isImplemented(Protocol::LegacyStreaming));
    }
    void aMouseIsNotAKeyboard() {
        QCOMPARE(findModel(0x01A4)->status, ModelStatus::Unsupported);
    }
    void boardsWithoutRgbBacklightAreUnsupported() {
        for (int pid : {0x0077, 0x00C3, 0x00CB, 0x00CD, 0x00CE, 0x00D2, // no backlight
                        0x00AB, 0x00C9, 0x00CA})                         // single-colour backlight
            QCOMPARE(findModel(pid)->status, ModelStatus::Unsupported);
    }
    void unknownPidsAreNotListed() {
        QVERIFY(findModel(0x0001) == nullptr);
        QVERIFY(findModel(0xFFFF) == nullptr);
    }
    void serviceModePidsAreRecognisedAndNeverTreatedAsAKeyboard() {
        QVERIFY(isServiceModePid(0x00E0)); // alt of the G80 3000N TKL RGB
        QVERIFY(isServiceModePid(0x00E1));
        QVERIFY(isServiceModePid(0x00E2));
        QVERIFY(!isServiceModePid(0x00C4));
        QVERIFY(findModel(0x00E0) == nullptr);
    }
    void supportedMeansVerifiedOrProbable() {
        QVERIFY(isSupported(*findModel(0x00C4)));
        QVERIFY(isSupported(*findModel(0x00B7)));
        QVERIFY(!isSupported(*findModel(0x00B8)));
        QVERIFY(!isSupported(*findModel(0x0077)));
    }
    // ---- the udev rule is generated from the table ---------------------------------------------------
    void theGeneratedRuleGrantsExactlyTheSupportedModels() {
        const std::string rule = generateUdevRule();
        std::string body; // the rule lines, without comments
        {
            std::size_t i = 0;
            while (i < rule.size()) {
                const auto nl = rule.find('\n', i);
                const std::string line = rule.substr(i, nl == std::string::npos ? std::string::npos : nl - i);
                if (!line.empty() && line[0] != '#') body += line + "\n";
                if (nl == std::string::npos) break;
                i = nl + 1;
            }
        }
        QVERIFY(body.find("ID_VENDOR_ID}==\"046a\"") != std::string::npos);
        QVERIFY(body.find("ID_USB_INTERFACE_NUM}==\"01\"") != std::string::npos);
        QVERIFY(body.find("TAG+=\"uaccess\"") != std::string::npos);
        QVERIFY(body.find("SUBSYSTEM==\"usb\"") == std::string::npos);
        QVERIFY(body.find("ATTRS{") == std::string::npos);
        const std::string pidList = [&] {
            const auto a = body.find("ID_MODEL_ID}==\"") + 15;
            return body.substr(a, body.find('"', a) - a);
        }();
        std::set<std::string> granted;
        for (std::size_t i = 0; i <= pidList.size();) {
            const auto bar = pidList.find('|', i);
            granted.insert(pidList.substr(i, bar == std::string::npos ? std::string::npos : bar - i));
            if (bar == std::string::npos) break;
            i = bar + 1;
        }
        std::set<std::string> expected;
        for (const ModelInfo &m : knownModels()) {
            if (!isSupported(m)) continue;
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%04x", m.pid);
            expected.insert(buf);
        }
        QCOMPARE(granted, expected);
        QCOMPARE(granted.size(), std::size_t(13));
    }
    void noServiceModeOrUnsupportedPidGetsAccess() {
        const std::string rule = generateUdevRule();
        for (const char *pid : {"00e0", "00e1", "00e2", "00b8", "01a4", "0077", "00c3"}) // incl. the not-implemented legacy board
            QVERIFY2(rule.find(pid) == std::string::npos, pid);
    }
    void onlyBoardsThisAppHasRunOnSkipTheQuestion() {
        QVERIFY(!needsConfirmation(0x00C4));  // verified here
        QVERIFY(needsConfirmation(0x00B7));   // not verified
        QVERIFY(!needsConfirmation(0x00B8));  // refused anyway: nothing to confirm
        QVERIFY(!needsConfirmation(0x1234));  // unlisted: refused anyway
    }
    // ---- when the app must not write to a device ------------------------------------------------------
    void supportedModelsMayBeWrittenTo() {
        QVERIFY(!writeBlockReason(0x00C4).has_value());   // verified
        QVERIFY(!writeBlockReason(0x00B7).has_value());   // probable: allowed (with a notice shown elsewhere)
    }
    void unsupportedModelsAreBlockedWithTheirReason() {
        const auto legacy = writeBlockReason(0x00B8);
        QVERIFY(legacy.has_value());
        QVERIFY(legacy->find("stream") != std::string::npos);
        QVERIFY(legacy->find("not implemented") != std::string::npos);
        QVERIFY(writeBlockReason(0x0077)->find("backlight") != std::string::npos);
        QVERIFY(writeBlockReason(0x01A4)->find("mouse") != std::string::npos);
    }
    void aBoardInServiceModeIsNeverWrittenTo() {
        const auto r = writeBlockReason(0x00E0);
        QVERIFY(r.has_value());
        QVERIFY(r->find("service") != std::string::npos);
    }
    void anUnlistedDeviceIsBlockedAndNamedByItsIds() {
        const auto r = writeBlockReason(0x1234);
        QVERIFY(r.has_value());
        QVERIFY(r->find("046a:1234") != std::string::npos);
    }
    // ---- how a device is shown to the user ------------------------------------------------------------
    void describesAVerifiedModel() {
        const DeviceDescription d = describeDevice(0x00C4);
        QCOMPARE(d.name, std::string("MX BOARD 2.0S FL RGB"));
        QCOMPARE(d.status, std::string("verified"));
        QVERIFY(d.note.empty());
    }
    void describesAnUnverifiedModelWithANotice() {
        const DeviceDescription d = describeDevice(0x00B7);
        QCOMPARE(d.status, std::string("not verified"));
        QVERIFY(!d.note.empty());
    }
    void describesUnsupportedUnlistedAndServiceModeDevices() {
        QCOMPARE(describeDevice(0x00B8).status, std::string("not implemented"));
        QVERIFY(describeDevice(0x00B8).note.find("stream") != std::string::npos);
        const DeviceDescription unlisted = describeDevice(0x1234);
        QCOMPARE(unlisted.status, std::string("unsupported"));
        QVERIFY(unlisted.name.find("046a:1234") != std::string::npos);
        const DeviceDescription service = describeDevice(0x00E0);
        QCOMPARE(service.status, std::string("unsupported"));
        QVERIFY(service.name.find("service") != std::string::npos);
    }
    void theCommittedRuleFileIsTheGeneratedOne() {
        QFile f(QStringLiteral(CCP_SOURCE_DIR "/packaging/udev/70-cherry-rgb.rules"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const std::string onDisk = f.readAll().toStdString();
        QVERIFY2(onDisk == generateUdevRule(),
                 "packaging/udev/70-cherry-rgb.rules differs from the model table: run `make udev-rule`");
    }
};

// ---- custom models (from the user's model files; docs/history/MULTI-MODEL-PROPOSAL.md) -------------------------------
class TstCustomModels : public QObject {
    Q_OBJECT
private slots:
    void cleanup() { clearCustomModels(); }
    void anUnlistedPidCanBeAddedAsAnUnverifiedStandardProtocolModel() {
        const auto rejected = setCustomModels({{0x1234, "My Cherry TKL"}});
        QVERIFY(rejected.empty());
        const ModelInfo *m = findModel(0x1234);
        QVERIFY(m);
        QCOMPARE(std::string(m->name), std::string("My Cherry TKL"));
        QCOMPARE(m->status, ModelStatus::Probable); // a file can never claim "verified" for a new board
        QCOMPARE(m->protocol, Protocol::Standard);
        QVERIFY(m->custom);
        QVERIFY(isSupported(*m));
        QVERIFY(!writeBlockReason(0x1234).has_value());
        QCOMPARE(describeDevice(0x1234).name, std::string("My Cherry TKL (custom model file)"));
    }
    void aCustomModelGetsUdevAccess() {
        QVERIFY(generateUdevRule().find("1234") == std::string::npos);
        setCustomModels({{0x1234, "X"}});
        QVERIFY(generateUdevRule().find("1234") != std::string::npos);
        clearCustomModels();
        QVERIFY(generateUdevRule().find("1234") == std::string::npos);
        QCOMPARE(knownModels().size(), std::size_t(24));
    }
    void aBuiltInRowCanBeRenamedButKeepsItsStatus() {
        QVERIFY(setCustomModels({{0x00C4, "My board"}}).empty());
        QCOMPARE(std::string(findModel(0x00C4)->name), std::string("My board"));
        QCOMPARE(findModel(0x00C4)->status, ModelStatus::Verified);
    }
    void aBoardWithoutRgbCanBeDeclaredToHaveItButOnlyAsUnverified() {
        QVERIFY(setCustomModels({{0x0077, "Actually RGB"}}).empty()); // an NBL row in the built-in table
        QCOMPARE(findModel(0x0077)->status, ModelStatus::Probable);
    }
    void theLegacyStreamingBoardCannotBeHijacked() {
        const auto rejected = setCustomModels({{0x00B8, "Pretend"}});
        QCOMPARE(rejected.size(), std::size_t(1));
        QCOMPARE(findModel(0x00B8)->status, ModelStatus::NotImplemented);
    }
    void serviceModePidsAndBadPidsAreRejected() {
        for (int pid : {0x00E0, 0x0000, 0xFFFF, -1, 0x10000})
            QCOMPARE(setCustomModels({{pid, "X"}}).size(), std::size_t(1));
        QCOMPARE(knownModels().size(), std::size_t(24));
    }
    void badNamesAreRejected() {
        QCOMPARE(setCustomModels({{0x1234, ""}}).size(), std::size_t(1));
        QCOMPARE(setCustomModels({{0x1234, std::string(65, 'a')}}).size(), std::size_t(1));
        QCOMPARE(setCustomModels({{0x1234, "bad\nname"}}).size(), std::size_t(1));
        QVERIFY(findModel(0x1234) == nullptr);
    }
    void aDuplicateInTheListIsRejectedAndTheFirstWins() {
        const auto rejected = setCustomModels({{0x1234, "first"}, {0x1234, "second"}});
        QCOMPARE(rejected.size(), std::size_t(1));
        QCOMPARE(std::string(findModel(0x1234)->name), std::string("first"));
    }
    void theMouseCannotBeTurnedIntoAKeyboardByAFile() {
        const auto rejected = setCustomModels({{0x01A4, "RGB mouse"}});
        QCOMPARE(rejected.size(), std::size_t(1));
        QVERIFY(rejected[0].find("keyboard") != std::string::npos);
        QCOMPARE(findModel(0x01A4)->status, ModelStatus::Unsupported);
        QVERIFY(writeBlockReason(0x01A4).has_value());
        QVERIFY(generateUdevRule().find("01a4") == std::string::npos);
    }
    void aModelWhoseProtocolIsNotImplementedIsNeverWritable() {
        // Whatever its status says, a model that speaks an unimplemented protocol is refused: isSupported decides.
        QVERIFY(writeBlockReason(0x00B8).has_value());
        const auto reason = writeBlockReason(0x00B8);
        QVERIFY(reason->find("not implemented") != std::string::npos);
    }
    void aRenamedBuiltInRowKeepsItsTierAndSaysItIsCustom() {
        QVERIFY(setCustomModels({{0x00C4, "My board"}}).empty());
        QCOMPARE(findModel(0x00C4)->status, ModelStatus::Verified);
        QVERIFY(findModel(0x00C4)->custom);
        QVERIFY(describeDevice(0x00C4).name.find("custom model file") != std::string::npos);
    }
    void settingModelsAgainReplacesTheEarlierOnes() {
        setCustomModels({{0x1234, "a"}});
        setCustomModels({{0x4321, "b"}});
        QVERIFY(findModel(0x1234) == nullptr);
        QVERIFY(findModel(0x4321));
    }
};

// Last in this binary: freezing cannot be undone.
class TstFrozenModels : public QObject {
    Q_OBJECT
private slots:
    void afterStartupTheTableCannotBeChanged() {
        QVERIFY(setCustomModels({{0x1234, "before"}}).empty());
        freezeModels();
        QVERIFY(modelsFrozen());
        const auto rejected = setCustomModels({{0x4321, "after"}});
        QCOMPARE(rejected.size(), std::size_t(1));
        QVERIFY(rejected[0].find("frozen") != std::string::npos);
        QVERIFY(findModel(0x4321) == nullptr);
        QVERIFY(findModel(0x1234)); // what was loaded before stays
        clearCustomModels();        // no effect either
        QVERIFY(findModel(0x1234));
    }
};

int main(int argc, char **argv) {
    int status = 0;
    {
        TstModels t;
        status |= QTest::qExec(&t, argc, argv);
    }
    {
        TstCustomModels t;
        status |= QTest::qExec(&t, argc, argv);
    }
    {
        TstFrozenModels t;
        status |= QTest::qExec(&t, argc, argv);
    }
    return status;
}
#include "tst_models.moc"
