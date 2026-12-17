#include <QtTest>

#include <fstream>

#include "backend/HidDescriptor.h"
#include "backend/HidrawDiscovery.h"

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
    void discoveryHandlesMissingSysfs() {
        DiscoveryPaths paths;
        paths.sysClassHidraw = "/nonexistent/for/sure";
        QVERIFY(findCherryControlNodes(paths).empty());
    }
};

QTEST_APPLESS_MAIN(TstHidDiscovery)
#include "tst_hid_discovery.moc"
