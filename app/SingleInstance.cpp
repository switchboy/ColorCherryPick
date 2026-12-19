#include "app/SingleInstance.h"

#include <QDir>
#include <QLockFile>
#include <QThread>
#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <QLocalSocket>
#include <QStandardPaths>

#include <unistd.h>

namespace ccp {

namespace {
constexpr int kProbeMs = 300;      // how long a second instance waits for the first
constexpr int kClientIdleMs = 1000; // a peer that connects and says nothing is dropped after this
constexpr qint64 kMaxMessage = 16;  // the only message is the word "raise"

// A folder only we can write to. Anything else (a shared /tmp, somebody else's folder) is not trusted for the socket:
// another user could plant a socket there and make every start of the app exit silently.
bool folderIsPrivate(const QString &dir) {
    const QFileInfo info(dir);
    return info.isDir() && info.ownerId() == getuid() &&
           !(info.permissions() & (QFileDevice::WriteGroup | QFileDevice::WriteOther));
}
} // namespace

SingleInstance::SingleInstance(const QString &socketPath, QObject *parent) : QObject(parent), m_path(socketPath) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    m_server.setMaxPendingConnections(8);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            connect(client, &QLocalSocket::readyRead, this, [this, client] {
                if (client->read(kMaxMessage).startsWith("raise")) emit raiseRequested();
                client->disconnectFromServer();
            });
            QTimer::singleShot(kClientIdleMs, client, [client] { client->disconnectFromServer(); });
        }
    });
}

QString SingleInstance::defaultSocketPath() {
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtime.isEmpty()) return runtime + "/colorcherrypick.sock";
    // No runtime folder: a folder of our own inside the temp dir, never the shared temp dir itself.
    const QString dir = QDir::tempPath() + "/colorcherrypick-" + QString::number(getuid());
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return dir + "/colorcherrypick.sock";
}

bool SingleInstance::acquire() {
    // A lock in a folder others can write to proves nothing and can be abused: run without one rather than trust it.
    if (!folderIsPrivate(QFileInfo(m_path).absolutePath())) return true;

    // The lock file decides who is first, atomically, and QLockFile recognises a lock left by a process that died.
    // (listen() alone is no lock: Qt lets a second server take over an address that is in use.)
    m_lock = std::make_unique<QLockFile>(m_path + ".lock");
    if (m_lock->tryLock(0)) {
        QLocalServer::removeServer(m_path); // a socket file left behind by an earlier crash
        m_server.listen(m_path);            // if this fails the app still runs: the lock was the point
        return true;
    }

    // Somebody else is the primary. It may still be starting up and not listening yet, so ask for a moment.
    for (int attempt = 0; attempt < 5; ++attempt) {
        QLocalSocket probe;
        probe.connectToServer(m_path);
        if (probe.waitForConnected(kProbeMs)) {
            probe.write("raise\n");
            probe.waitForBytesWritten(kProbeMs);
            probe.disconnectFromServer();
            return false;
        }
        QThread::msleep(100);
    }
    // A lock is held but nothing answers (a hung process): start anyway rather than lock the user out of their keyboard.
    m_lock.reset();
    return true;
}

} // namespace ccp
