#include <QtTest>

#include <fstream>

#include "backend/HidDescriptor.h"
#include "backend/HidrawBackend.h"
#include "backend/HidrawDiscovery.h"
#include <unistd.h>

using namespace ccp;
using Bytes = std::vector<std::uint8_t>;

namespace {

// The vendor section of the report descriptor of a real 046a:00c4, interface 1 (read from sysfs: a description of the
// reports, not report contents): page 0xFF1C, report id 4 with an Output item and an Input item of 8 bits x 63.
const Bytes kRealVendorSection = {0x06, 0x1c, 0xff, 0x09, 0x92, 0xa1, 0x01, 0x85, 0x04, 0x19, 0x00, 0x2a, 0xff, 0x00,
                                  0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x3f, 0x91, 0x00,   // Output 8 x 63
                                  0x19, 0x00, 0x29, 0xff, 0x81, 0x00, 0xc0};                        // Input  8 x 63
// A second vendor collection of another shape (report id 5, 8 x 8 Output only) as the same interface also carries.
const Bytes kOtherVendorSection = {0x06, 0x1c, 0xff, 0x09, 0x92, 0xa1, 0x01, 0x85, 0x05, 0x19, 0x00, 0x29, 0xff,
                                   0x15, 0x00, 0x25, 0xff, 0x75, 0x08, 0x95, 0x08, 0x91, 0x00, 0xc0};
const Bytes kKeyboardSection = {0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01, 0xc0};
Bytes join(std::initializer_list<const Bytes *> parts) {
    Bytes out;
    for (const Bytes *p : parts) out.insert(out.end(), p->begin(), p->end());
    return out;
}
const Bytes kVendorDescriptor = join({&kKeyboardSection, &kRealVendorSection, &kOtherVendorSection});
const Bytes kKeyboardOnly = {0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x04, 0xc0}; // id 4, but the generic desktop page

void writeFile(const QString &path, const Bytes &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    std::ofstream out(path.toStdString(), std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

void addNode(const QString &root, const QString &name, const QString &hidId, const Bytes &desc,
             const QString &phys = QString()) {
    const QString dir = root + "/sys/" + name + "/device/";
    const QByteArray uevent = ("DRIVER=hid-generic\nHID_ID=" + hidId + "\nHID_NAME=x\n" +
                               (phys.isEmpty() ? QString() : "HID_PHYS=" + phys + "\n")).toUtf8();
    writeFile(dir + "uevent", Bytes(uevent.begin(), uevent.end()));
    writeFile(dir + "report_descriptor", desc);
}

} // namespace

class TstHidDiscovery : public QObject {
    Q_OBJECT
private slots:
    // A node qualifies only if its report id 4 has the SHAPE this app sends: Output and Input items of 8 bits x 63.
    void theRealVendorSectionQualifies() {
        QVERIFY(descriptorDeclaresControlReport(kVendorDescriptor, 0xFF1C, 4, 63));
        QVERIFY(descriptorDeclaresControlReport(kRealVendorSection, 0xFF1C, 4, 63));
    }
    void aReportOfAnotherSizeDoesNot() {
        QVERIFY(!descriptorDeclaresControlReport(kVendorDescriptor, 0xFF1C, 4, 62));
        QVERIFY(!descriptorDeclaresControlReport(kVendorDescriptor, 0xFF1C, 4, 64));
        QVERIFY(!descriptorDeclaresControlReport(kVendorDescriptor, 0xFF1C, 5, 63)); // id 5 is 8 bytes
        QVERIFY(!descriptorDeclaresControlReport(kOtherVendorSection, 0xFF1C, 5, 8)); // right size, but no Input item
    }
    void bothAnOutputAndAnInputItemAreRequired() {
        Bytes outputOnly = kRealVendorSection;
        // cut the Input item (19 00 29 ff 81 00) out
        outputOnly.erase(outputOnly.begin() + 25, outputOnly.begin() + 31);
        QVERIFY(!descriptorDeclaresControlReport(outputOnly, 0xFF1C, 4, 63));
    }
    void pageAndIdMustMatch() {
        QVERIFY(!descriptorDeclaresControlReport(kVendorDescriptor, 0xFF1C, 6, 63));
        QVERIFY(!descriptorDeclaresControlReport(kVendorDescriptor, 0xFF00, 4, 63));
        QVERIFY(!descriptorDeclaresControlReport(kKeyboardOnly, 0xFF1C, 4, 63)); // id 4 exists, under another page
    }
    void theOrderOfPageAndIdInsideTheDescriptorDoesNotMatter() {
        // Report ID before Usage Page: a valid descriptor too.
        const Bytes idFirst = {0x85, 0x04, 0x06, 0x1c, 0xff, 0x75, 0x08, 0x95, 0x3f, 0x91, 0x00, 0x81, 0x00};
        QVERIFY(descriptorDeclaresControlReport(idFirst, 0xFF1C, 4, 63));
    }
    void pushAndPopRestoreTheGlobalItems() {
        // size/count are set, pushed, changed, popped: the Output item after the pop uses the restored 8 x 63
        const Bytes d = {0x06, 0x1c, 0xff, 0x85, 0x04, 0x75, 0x08, 0x95, 0x3f, 0xa4 /*push*/, 0x95, 0x01, 0xb4 /*pop*/,
                         0x91, 0x00, 0x81, 0x00};
        QVERIFY(descriptorDeclaresControlReport(d, 0xFF1C, 4, 63));
    }
    void descriptorSurvivesGarbage() {
        QVERIFY(!descriptorDeclaresControlReport({}, 0xFF1C, 4, 63));
        QVERIFY(!descriptorDeclaresControlReport({0x06, 0x1c}, 0xFF1C, 4, 63));   // truncated item
        QVERIFY(!descriptorDeclaresControlReport({0xFE}, 0xFF1C, 4, 63));          // truncated long item
        // A long item must be skipped, not misparsed as 0x85 0x04.
        QVERIFY(!descriptorDeclaresControlReport({0x06, 0x1c, 0xff, 0xFE, 0x02, 0x00, 0x85, 0x04}, 0xFF1C, 4, 63));
    }
    void discoveryPicksOnlyMatchingCherryNodes() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw1", "0003:0000046A:000000C4", kKeyboardOnly);   // wrong interface
        addNode(root, "hidraw2", "0003:0000046A:000000C4", kVendorDescriptor); // match
        addNode(root, "hidraw3", "0003:00000D8C:00000014", kVendorDescriptor); // other vendor
        addNode(root, "hidraw4", "garbage", kVendorDescriptor);                // bad uevent

        DiscoveryPaths paths;
        paths.sysClassHidraw = (root + "/sys").toStdString();
        paths.devRoot = "/dev";
        const auto nodes = findCherryControlNodes(paths);
        QCOMPARE(nodes.size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(nodes[0].devPath), QString("/dev/hidraw2"));
        QCOMPARE(nodes[0].vendorId, std::uint16_t(0x046a));
        QCOMPARE(nodes[0].productId, std::uint16_t(0x00c4));
    }
    // The report shape (8 bits x 63, Output and Input) that must follow the id for a descriptor to qualify.
    static Bytes withShape(Bytes prefix) {
        const Bytes shape = {0x75, 0x08, 0x95, 0x3f, 0x91, 0x00, 0x81, 0x00};
        prefix.insert(prefix.end(), shape.begin(), shape.end());
        return prefix;
    }
    void longItemsAreSkippedWithTheirExactLength() {
        // HID long item: 0xFE, data size, long-item tag, then `size` data bytes (3 + size in total).
        // Data bytes that look like a Report ID item (0x85 0x04) must be skipped...
        QVERIFY(!descriptorDeclaresControlReport(withShape({0x06, 0x1c, 0xff, 0xFE, 0x02, 0x00, 0x85, 0x04}), 0xFF1C, 4, 63));
        // ...and the real Report ID right after the long item must be found. Together these
        // pin the length exactly: an off-by-one in either direction fails one of them.
        QVERIFY(descriptorDeclaresControlReport(withShape({0x06, 0x1c, 0xff, 0xFE, 0x01, 0x00, 0x09, 0x85, 0x04}), 0xFF1C, 4, 63));
        QVERIFY(descriptorDeclaresControlReport(withShape({0x06, 0x1c, 0xff, 0xFE, 0x00, 0x00, 0x85, 0x04}), 0xFF1C, 4, 63));
    }
    void descriptorHonoursPushAndPopForThePageToo() {
        // Page 0xFF1C, Push, switch to the generic desktop page, Pop, then report id 4:
        // after the Pop the page is 0xFF1C again, so the report belongs to it.
        QVERIFY(descriptorDeclaresControlReport(withShape({0x06, 0x1c, 0xff, 0xa4, 0x05, 0x01, 0xb4, 0x85, 0x04}), 0xFF1C, 4, 63));
        // Without the Pop the page stays the generic desktop page.
        QVERIFY(!descriptorDeclaresControlReport(withShape({0x06, 0x1c, 0xff, 0xa4, 0x05, 0x01, 0x85, 0x04}), 0xFF1C, 4, 63));
    }
    void nodesAreOrderedNumericallyNotAlphabetically() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        for (const char *name : {"hidraw10", "hidraw2", "hidraw1"})
            addNode(root, name, "0003:0000046A:000000C4", kVendorDescriptor);
        DiscoveryPaths paths;
        paths.sysClassHidraw = (root + "/sys").toStdString();
        const auto nodes = findCherryControlNodes(paths);
        QCOMPARE(nodes.size(), std::size_t(3));
        QCOMPARE(QString::fromStdString(nodes[0].devPath), QString("/dev/hidraw1"));
        QCOMPARE(QString::fromStdString(nodes[1].devPath), QString("/dev/hidraw2"));
        QCOMPARE(QString::fromStdString(nodes[2].devPath), QString("/dev/hidraw10"));
    }
    void permissionMessageNamesTheNodeThatFailed() {
        if (geteuid() == 0) QSKIP("root ignores file permissions");
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw7", "0003:0000046A:000000C4", kVendorDescriptor);
        QDir().mkpath(root + "/dev");
        QFile node(root + "/dev/hidraw7");
        QVERIFY(node.open(QIODevice::WriteOnly));
        node.close();
        QVERIFY(QFile::setPermissions(node.fileName(), QFileDevice::Permissions()));

        HidrawBackend::Options o;
        o.discovery.sysClassHidraw = (root + "/sys").toStdString();
        o.discovery.devRoot = (root + "/dev").toStdString();
        HidrawBackend b(o);
        const Status s = b.open();
        QCOMPARE(s.code(), ErrorCode::PermissionDenied);
        QVERIFY(s.message().find("hidraw7") != std::string::npos);
        QVERIFY(s.message().find("udev") != std::string::npos);
    }
    void theOpenedDeviceIsReportedWithItsIds() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw3", "0003:0000046A:000000B7", kVendorDescriptor); // an 8.0 TKL
        QDir().mkpath(root + "/dev");
        QFile node(root + "/dev/hidraw3");
        QVERIFY(node.open(QIODevice::WriteOnly));
        node.close();
        HidrawBackend::Options o;
        o.discovery.sysClassHidraw = (root + "/sys").toStdString();
        o.discovery.devRoot = (root + "/dev").toStdString();
        o.nodeCheck = [](int, const HidrawNode &) { return true; }; // a regular file is no hidraw node: skip the ioctl
        HidrawBackend b(o);
        QVERIFY(!b.device().has_value()); // nothing open yet
        QVERIFY(b.open().ok());
        QVERIFY(b.device().has_value());
        QCOMPARE(b.device()->vendorId, std::uint16_t(0x046a));
        QCOMPARE(b.device()->productId, std::uint16_t(0x00B7));
        b.close();
        QVERIFY(!b.device().has_value());
    }
    void aBluetoothOrVirtualNodeIsNotACherryUsbKeyboard() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw1", "0005:0000046A:000000C4", kVendorDescriptor); // bus 5: Bluetooth
        addNode(root, "hidraw2", "0003:0000046A:000000C4", kVendorDescriptor); // bus 3: USB
        DiscoveryPaths paths{(root + "/sys").toStdString(), (root + "/dev").toStdString()};
        const auto nodes = findCherryControlNodes(paths);
        QCOMPARE(nodes.size(), std::size_t(1));
        QVERIFY(nodes[0].devPath.find("hidraw2") != std::string::npos);
    }
    void idsThatDoNotFitSixteenBitsAreNotTruncatedIntoACherry() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw1", "0003:0001046A:000000C4", kVendorDescriptor); // vendor 0x1046A, not 0x046A
        addNode(root, "hidraw2", "0003:0000046A:000100C4", kVendorDescriptor); // product 0x100C4
        addNode(root, "hidraw3", "0003:0000046A:zz", kVendorDescriptor);       // not hex
        DiscoveryPaths paths{(root + "/sys").toStdString(), (root + "/dev").toStdString()};
        QVERIFY(findCherryControlNodes(paths).empty());
    }
    void aHostileNodeNameWithAHugeNumberDoesNotThrow() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw99999999999999999999999", "0003:0000046A:000000C4", kVendorDescriptor);
        addNode(root, "hidraw2", "0003:0000046A:000000C4", kVendorDescriptor);
        DiscoveryPaths paths{(root + "/sys").toStdString(), (root + "/dev").toStdString()};
        const auto nodes = findCherryControlNodes(paths); // must neither throw nor terminate
        QCOMPARE(nodes.size(), std::size_t(2));
        QVERIFY(nodes[0].devPath.find("hidraw2") != std::string::npos); // the huge one sorts last
    }
    void anOversizedDescriptorIsNotReadWholeAndSoNotMatched() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        Bytes big(kMaxDescriptorBytes + 100, 0x00);
        big.insert(big.end(), kVendorDescriptor.begin(), kVendorDescriptor.end()); // the report sits beyond the cap
        addNode(root, "hidraw1", "0003:0000046A:000000C4", big);
        DiscoveryPaths paths{(root + "/sys").toStdString(), (root + "/dev").toStdString()};
        QVERIFY(findCherryControlNodes(paths).empty());
    }
    void theOpenedNodeIsCheckedAgainstWhatDiscoverySaw() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw3", "0003:0000046A:000000B7", kVendorDescriptor);
        QDir().mkpath(root + "/dev");
        QFile node(root + "/dev/hidraw3");
        QVERIFY(node.open(QIODevice::WriteOnly));
        node.close();
        HidrawBackend::Options o;
        o.discovery.sysClassHidraw = (root + "/sys").toStdString();
        o.discovery.devRoot = (root + "/dev").toStdString();
        int checks = 0;
        o.nodeCheck = [&](int, const HidrawNode &n) { // another device took over the node name
            ++checks;
            return n.productId == 0x1234;
        };
        HidrawBackend b(o);
        const Status s = b.open();
        QVERIFY(!s.ok());
        QCOMPARE(checks, 1);
        QVERIFY(!b.isOpen());
        QVERIFY(!b.device().has_value());
        QCOMPARE(s.code(), ErrorCode::DeviceNotFound);
        // The message must make the user wary of applying, and say that the app recovers by itself.
        const QString message = QString::fromStdString(s.message());
        QVERIFY2(message.contains("nothing was written"), qPrintable(message));
        QVERIFY2(message.contains("reconnect", Qt::CaseInsensitive), qPrintable(message));
        QVERIFY2(message.contains("before you apply", Qt::CaseInsensitive), qPrintable(message));
    }
    void aNodeTheUserMayNotOpenSaysWhichUdevRuleIsMissingOrWasRemoved() {
        if (::geteuid() == 0) QSKIP("root can open anything");
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw3", "0003:0000046A:000000C4", kVendorDescriptor);
        QDir().mkpath(root + "/dev");
        QFile node(root + "/dev/hidraw3");
        QVERIFY(node.open(QIODevice::WriteOnly));
        node.close();
        QVERIFY(QFile::setPermissions(root + "/dev/hidraw3", QFileDevice::Permissions()));
        HidrawBackend::Options o;
        o.discovery.sysClassHidraw = (root + "/sys").toStdString();
        o.discovery.devRoot = (root + "/dev").toStdString();
        HidrawBackend b(o);
        const Status s = b.open();
        QCOMPARE(s.code(), ErrorCode::PermissionDenied);
        const QString message = QString::fromStdString(s.message());
        QVERIFY2(message.contains("70-cherry-rgb.rules"), qPrintable(message)); // names the file, also useful if it was removed
        QVERIFY2(message.contains("missing") || message.contains("removed"), qPrintable(message));
        QVERIFY2(message.contains("replug"), qPrintable(message));
    }
    // ---- which keyboard: the physical USB port identifies it ---------------------------------------------
    void theUsbPortIsTakenFromHidPhysWithoutTheInterfaceSuffix() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw5", "0003:0000046A:000000C4", kVendorDescriptor, "usb-0000:0a:00.3-2/input1");
        addNode(root, "hidraw9", "0003:0000046A:000000B7", kVendorDescriptor, "usb-0000:0a:00.3-4/input1");
        addNode(root, "hidraw7", "0003:0000046A:000000C4", kVendorDescriptor); // no HID_PHYS at all
        DiscoveryPaths paths{(root + "/sys").toStdString(), (root + "/dev").toStdString()};
        const auto nodes = findCherryControlNodes(paths);
        QCOMPARE(nodes.size(), std::size_t(3));
        QCOMPARE(QString::fromStdString(nodes[0].port), QString("usb-0000:0a:00.3-2")); // hidraw5
        QCOMPARE(QString::fromStdString(nodes[1].port), QString());                      // hidraw7
        QCOMPARE(QString::fromStdString(nodes[2].port), QString("usb-0000:0a:00.3-4")); // hidraw9
    }
    void theBackendListsEveryKeyboardItCouldOpen() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw5", "0003:0000046A:000000C4", kVendorDescriptor, "usb-0000:0a:00.3-2/input1");
        addNode(root, "hidraw9", "0003:0000046A:000000B7", kVendorDescriptor, "usb-0000:0a:00.3-4/input1");
        HidrawBackend::Options o;
        o.discovery.sysClassHidraw = (root + "/sys").toStdString();
        o.discovery.devRoot = (root + "/dev").toStdString();
        HidrawBackend b(o);
        const auto devices = b.availableDevices();
        QCOMPARE(devices.size(), std::size_t(2));
        QCOMPARE(devices[0].productId, std::uint16_t(0x00C4));
        QCOMPARE(QString::fromStdString(devices[0].port), QString("usb-0000:0a:00.3-2"));
        QCOMPARE(devices[1].productId, std::uint16_t(0x00B7));
    }
    void aSelectedKeyboardIsTheOneThatIsOpenedAndNeverReplacedByAnother() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        addNode(root, "hidraw5", "0003:0000046A:000000C4", kVendorDescriptor, "usb-0000:0a:00.3-2/input1");
        addNode(root, "hidraw9", "0003:0000046A:000000B7", kVendorDescriptor, "usb-0000:0a:00.3-4/input1");
        QDir().mkpath(root + "/dev");
        for (const char *n : {"hidraw5", "hidraw9"}) {
            QFile node(root + "/dev/" + n);
            QVERIFY(node.open(QIODevice::WriteOnly));
        }
        HidrawBackend::Options o;
        o.discovery.sysClassHidraw = (root + "/sys").toStdString();
        o.discovery.devRoot = (root + "/dev").toStdString();
        o.nodeCheck = [](int, const HidrawNode &) { return true; };
        HidrawBackend b(o);
        b.selectDevice("usb-0000:0a:00.3-4"); // the second keyboard
        QVERIFY(b.open().ok());
        QCOMPARE(b.device()->productId, std::uint16_t(0x00B7));
        b.close();
        b.selectDevice("usb-0000:0a:00.3-2");
        QVERIFY(b.open().ok());
        QCOMPARE(b.device()->productId, std::uint16_t(0x00C4));
        b.close();
        b.selectDevice("usb-0000:0a:00.3-9"); // not connected: NOT replaced by one of the others
        const Status s = b.open();
        QCOMPARE(s.code(), ErrorCode::DeviceNotFound);
        QVERIFY(QString::fromStdString(s.message()).contains("selected"));
        QVERIFY(!b.isOpen());
        b.selectDevice(""); // no selection: the first one, as before
        QVERIFY(b.open().ok());
        QCOMPARE(b.device()->productId, std::uint16_t(0x00C4));
    }
    void discoveryHandlesMissingSysfs() {
        DiscoveryPaths paths;
        paths.sysClassHidraw = "/nonexistent/for/sure";
        QVERIFY(findCherryControlNodes(paths).empty());
    }
};

QTEST_APPLESS_MAIN(TstHidDiscovery)
#include "tst_hid_discovery.moc"
