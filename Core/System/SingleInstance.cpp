#include "SingleInstance.h"

#include <QLocalSocket>

namespace {
const QString kName = QStringLiteral("VYTRIX-single-instance");
}

bool SingleInstance::activateExisting()
{
    QLocalSocket socket;
    socket.connectToServer(kName);
    if (!socket.waitForConnected(300))
        return false;

    socket.write("show");
    socket.waitForBytesWritten(300);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::requestQuitExisting()
{
    QLocalSocket socket;
    socket.connectToServer(kName);
    if (!socket.waitForConnected(300)) return false;
    socket.write("quit");
    const bool sent = socket.waitForBytesWritten(500);
    socket.disconnectFromServer();
    return sent;
}

bool SingleInstance::otherInstanceRunning()
{
    QLocalSocket socket;
    socket.connectToServer(kName);
    const bool connected = socket.waitForConnected(200);
    if (connected) socket.disconnectFromServer();
    return connected;
}

void SingleInstance::listen()
{
    QLocalServer::removeServer(kName);
    m_server.listen(kName);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            connect(client, &QLocalSocket::readyRead, this, [this, client] {
                const QByteArray command = client->readAll();
                if (command.startsWith("quit")) emit quitRequested();
                else emit showRequested();
                client->disconnectFromServer();
            });
        }
    });
}
