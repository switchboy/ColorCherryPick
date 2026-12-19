#include <QtTest>

#include <fstream>

#include "backend/HidDescriptor.h"
#include "backend/HidrawBackend.h"
#include "backend/HidrawDiscovery.h"
#include <unistd.h>

using namespace ccp;
using Bytes = std::vector<std::uint8_t>;

namespace {

// Vendor section as seen on a real 046a:00c4 interface 1: page 0xFF1C, report id 4.
const Bytes kVendorDescriptor = {0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01, 0xc0, // keyboard
                                 0x06, 0x1c, 0xff, 0x09, 0x92, 0xa1, 0x01, 0x85, 0x04, // vendor id 4
                                 0x19, 0x00, 0x2a, 0xff, 0x00, 0xc0,
                                 0x06, 0x1c, 0xff, 0x09, 0x92, 0xa1, 0x01, 0x85, 0x05, 0xc0};
const Bytes kKeyboardOnly = {0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x04, 0xc0};

void writeFile(const QString &path, const Bytes &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    std::ofstream out(path.toStdString(), std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

void addNode(const QString &root, const QString &name, const QString &hidId, const Bytes &desc) {
    const QString dir = root + "/sys/" + name + "/device/";
    const QByteArray uevent = ("DRIVER=hid-generic\nHID_ID=" + hidId + "\nHID_NAME=x\n").toUtf8();
    writeFile(dir + "uevent", Bytes(uevent.begin(), uevent.end()));
    writeFile(dir + "report_descriptor", desc);
}

} // namespace

class TstHidDiscovery : public QObject {
    Q_OBJECT
private slots:
    void descriptorFindsVendorReport() {
        QVERIFY(descriptorHasReport(kVendorDescriptor, 0xFF1C, 4));
        QVERIFY(descriptorHasReport(kVendorDescriptor, 0xFF1C, 5));
    }
    void descriptorRequiresMatchingPageAndId() {
        QVERIFY(!descriptorHasReport(kVendorDescriptor, 0xFF1C, 6));
        QVERIFY(!descriptorHasReport(kVendorDescriptor, 0xFF00, 4));
        // Report id 4 exists but under the generic desktop page.
        QVERIFY(!descriptorHasReport(kKeyboardOnly, 0xFF1C, 4));
    }
    void descriptorSurvivesGarbage() {
        QVERIFY(!descriptorHasReport({}, 0xFF1C, 4));
        QVERIFY(!descriptorHasReport({0x06, 0x1c}, 0xFF1C, 4));     // truncated item
        QVERIFY(!descriptorHasReport({0xFE}, 0xFF1C, 4));            // truncated long item
        // A long item must be skipped, not misparsed as 0x85 0x04.
        QVERIFY(!descriptorHasReport({0x06, 0x1c, 0xff, 0xFE, 0x02, 0x00, 0x85, 0x04}, 0xFF1C, 4));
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
    void longItemsAreSkippedWithTheirExactLength() {
        // HID long item: 0xFE, data size, long-item tag, then `size` data bytes (3 + size in total).
        // Data bytes that look like a Report ID item (0x85 0x04) must be skipped...
        QVERIFY(!descriptorHasReport({0x06, 0x1c, 0xff, 0xFE, 0x02, 0x00, 0x85, 0x04}, 0xFF1C, 4));
        // ...and the real Report ID right after the long item must be found. Together these
        // pin the length exactly: an off-by-one in either direction fails one of them.
        QVERIFY(descriptorHasReport({0x06, 0x1c, 0xff, 0xFE, 0x01, 0x00, 0x09, 0x85, 0x04}, 0xFF1C, 4));
        QVERIFY(descriptorHasReport({0x06, 0x1c, 0xff, 0xFE, 0x00, 0x00, 0x85, 0x04}, 0xFF1C, 4));
    }
    void descriptorHonoursPushAndPop() {
        // Page 0xFF1C, Push, switch to the generic desktop page, Pop, then report id 4:
        // after the Pop the page is 0xFF1C again, so the report belongs to it.
        const Bytes d = {0x06, 0x1c, 0xff, 0xa4, 0x05, 0x01, 0xb4, 0x85, 0x04};
        QVERIFY(descriptorHasReport(d, 0xFF1C, 4));
        // Without the Pop the same report id sits under the generic desktop page.
        const Bytes noPop = {0x06, 0x1c, 0xff, 0xa4, 0x05, 0x01, 0x85, 0x04};
        QVERIFY(!descriptorHasReport(noPop, 0xFF1C, 4));
        QVERIFY(descriptorHasReport(noPop, 0x0001, 4));
        // A Pop with nothing pushed must not crash or change anything.
        QVERIFY(!descriptorHasReport({0xb4, 0xb4, 0x85, 0x04}, 0xFF1C, 4));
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
    }
    void discoveryHandlesMissingSysfs() {
        DiscoveryPaths paths;
        paths.sysClassHidraw = "/nonexistent/for/sure";
        QVERIFY(findCherryControlNodes(paths).empty());
    }
};

QTEST_APPLESS_MAIN(TstHidDiscovery)
#include "tst_hid_discovery.moc"
