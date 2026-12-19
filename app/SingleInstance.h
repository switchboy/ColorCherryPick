#pragma once

#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>

#include <memory>

namespace ccp {

// Only one window talks to the keyboard at a time. The first instance listens on a socket in the user's runtime
// folder; a later one asks it to come forward and quits. Nothing but the word "raise" ever travels over it.
class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString &socketPath, QObject *parent = nullptr);

    // true: this is the first instance (or locking is impossible, then the app runs anyway).
    // false: another instance is running and has been asked to raise its window.
    bool acquire();

    static QString defaultSocketPath(); // $XDG_RUNTIME_DIR/colorcherrypick.sock, else a per-user file in the temp dir

signals:
    void raiseRequested();

private:
    QString m_path;
    QLocalServer m_server;
    std::unique_ptr<QLockFile> m_lock; // held for the lifetime of the first instance
};

} // namespace ccp
