#include "app/SingleInstance.h"

#include <QDir>
#include <QLocalSocket>
#include <QStandardPaths>

#include <unistd.h>

namespace ccp {

SingleInstance::SingleInstance(const QString &socketPath, QObject *parent) : QObject(parent), m_path(socketPath) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            connect(client, &QLocalSocket::readyRead, this, [this, client] {
                if (client->readAll().startsWith("raise")) emit raiseRequested();
                client->disconnectFromServer();
            });
        }
    });
}

QString SingleInstance::defaultSocketPath() {
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtime.isEmpty()) return runtime + "/colorcherrypick.sock";
    return QDir::tempPath() + "/colorcherrypick-" + QString::number(getuid()) + ".sock";
}

bool SingleInstance::acquire() {
    QLocalSocket probe;
    probe.connectToServer(m_path);
    if (probe.waitForConnected(500)) { // somebody is listening: they are the primary
        probe.write("raise\n");
        probe.waitForBytesWritten(500);
        probe.disconnectFromServer();
        return false;
    }
    QLocalServer::removeServer(m_path); // nobody answered: a file left by a crash is stale
    // If listening fails (unwritable folder) the app still starts: a missing lock must not lock the user out.
    m_server.listen(m_path);
    return true;
}

} // namespace ccp
