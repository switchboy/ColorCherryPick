#include <QtTest>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "backend/UsbInfo.h"

using namespace ccp;

namespace {
void writeAttr(const QString &dir, const QString &name, const QByteArray &value) {
    QDir().mkpath(dir);
    QFile f(dir + "/" + name);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(value);
}
// A USB device directory as the kernel shows it under /sys/bus/usb/devices.
void addDevice(const QString &root, const QString &name, const QString &vendor, const QString &product, int bus, int dev,
               const QString &manufacturer = {}, const QString &productName = {}, const QString &serial = {}) {
    const QString dir = root + "/" + name;
    writeAttr(dir, "idVendor", (vendor + "\n").toUtf8());
    writeAttr(dir, "idProduct", (product + "\n").toUtf8());
    writeAttr(dir, "busnum", QByteArray::number(bus) + "\n");
    writeAttr(dir, "devnum", QByteArray::number(dev) + "\n");
    if (!manufacturer.isEmpty()) writeAttr(dir, "manufacturer", (manufacturer + "\n").toUtf8());
    if (!productName.isEmpty()) writeAttr(dir, "product", (productName + "\n").toUtf8());
    if (!serial.isEmpty()) writeAttr(dir, "serial", (serial + "\n").toUtf8());
}
} // namespace

class TstUsbInfo : public QObject {
    Q_OBJECT
private slots:
    void listsOnlyDevicesOfTheWantedVendorInTheShapeOfLsusb() {
        QTemporaryDir tmp;
        const QString root = tmp.path();
        addDevice(root, "1-2", "046a", "00c4", 1, 5, "Cherry GmbH", "CHERRY MX BOARD 2.0S FL RGB");
        addDevice(root, "1-3", "0d8c", "0014", 1, 6, "C-Media", "USB Audio");           // another vendor
        addDevice(root, "3-1", "046A", "01a4", 3, 2, "Cherry GmbH", "MC 2.1");          // upper case hex is fine
        QDir().mkpath(root + "/1-2:1.1");                                                 // an interface: no idVendor
        const auto devices = listUsbDevices(0x046a, root.toStdString());
        QCOMPARE(devices.size(), std::size_t(2));
        QCOMPARE(QString::fromStdString(formatLsusbLine(devices[0])),
                 QString("Bus 001 Device 005: ID 046a:00c4 Cherry GmbH CHERRY MX BOARD 2.0S FL RGB"));
        QCOMPARE(QString::fromStdString(formatLsusbLine(devices[1])), QString("Bus 003 Device 002: ID 046a:01a4 Cherry GmbH MC 2.1"));
    }
    void serialNumbersAreNeverCollected() {
        QTemporaryDir tmp;
        const QString root = tmp.path();
        addDevice(root, "1-2", "046a", "00c4", 1, 5, "Cherry GmbH", "CHERRY MX BOARD", "SN-1234567890");
        const auto devices = listUsbDevices(0x046a, root.toStdString());
        QCOMPARE(devices.size(), std::size_t(1));
        const QString line = QString::fromStdString(formatLsusbLine(devices[0]));
        QVERIFY(!line.contains("1234567890"));
        QVERIFY(!line.contains("SN-"));
    }
    void aDeviceWithoutNameStringsStillGetsALine() {
        QTemporaryDir tmp;
        const QString root = tmp.path();
        addDevice(root, "1-2", "046a", "00e0", 1, 7); // a board in service mode may say nothing
        const auto devices = listUsbDevices(0x046a, root.toStdString());
        QCOMPARE(devices.size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(formatLsusbLine(devices[0])), QString("Bus 001 Device 007: ID 046a:00e0"));
    }
    void aMissingOrHostileTreeNeverThrowsAndNeverGivesGarbage() {
        QVERIFY(listUsbDevices(0x046a, "/definitely/not/there").empty());
        QTemporaryDir tmp;
        const QString root = tmp.path();
        addDevice(root, "1-2", "zzzz", "00c4", 1, 5);                // not hex
        addDevice(root, "1-3", "046a", "1234567890123", 1, 5);       // too long
        writeAttr(root + "/1-4", "idVendor", "046a\n");              // product id missing altogether
        QVERIFY(listUsbDevices(0x046a, root.toStdString()).empty());
    }
    void nameStringsAreCappedAndStrippedOfControlCharacters() {
        QTemporaryDir tmp;
        const QString root = tmp.path();
        addDevice(root, "1-2", "046a", "00c4", 1, 5, QString("Che\x1b[31mrry\n").left(20), QString(500, 'x'));
        const auto devices = listUsbDevices(0x046a, root.toStdString());
        QCOMPARE(devices.size(), std::size_t(1));
        const QString line = QString::fromStdString(formatLsusbLine(devices[0]));
        QVERIFY(!line.contains(QChar(0x1b)));
        QVERIFY(line.size() < 200);
    }
    void devicesComeOutInBusAndDeviceOrderAndAreCapped() {
        QTemporaryDir tmp;
        const QString root = tmp.path();
        addDevice(root, "2-1", "046a", "00c4", 2, 1);
        addDevice(root, "1-9", "046a", "00c4", 1, 9);
        addDevice(root, "1-2", "046a", "00c4", 1, 2);
        const auto devices = listUsbDevices(0x046a, root.toStdString());
        QCOMPARE(devices.size(), std::size_t(3));
        QCOMPARE(devices[0].device, 2);
        QCOMPARE(devices[1].device, 9);
        QCOMPARE(devices[2].bus, 2);
        for (int i = 0; i < 30; ++i) addDevice(root, QString("5-%1").arg(i), "046a", "00c4", 5, i + 1);
        QVERIFY(listUsbDevices(0x046a, root.toStdString()).size() <= kMaxUsbDevicesListed);
    }
};

QTEST_APPLESS_MAIN(TstUsbInfo)
#include "tst_usb_info.moc"
