#include "tcpdatasource.h"
#include <QAbstractSocket>

TcpDataSource::TcpDataSource(QObject *parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
{
    connect(m_socket, &QTcpSocket::readyRead,
            this,     &TcpDataSource::onReadyRead);

    connect(m_socket, &QTcpSocket::connected,
            this,     &TcpDataSource::connected);

    connect(m_socket, &QTcpSocket::disconnected,
            this,     &TcpDataSource::disconnected);

    connect(m_socket,
            QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
            this, &TcpDataSource::onSocketError);
}

TcpDataSource::~TcpDataSource()
{
    disconnectSource();
}

void TcpDataSource::setHost(const QString &ip, int port)
{
    m_ip   = ip;
    m_port = port;
}

void TcpDataSource::connectSource()
{
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        return;
    }
    m_socket->connectToHost(m_ip, static_cast<quint16>(m_port));
}

void TcpDataSource::disconnectSource()
{
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState) {
            m_socket->waitForDisconnected(1000);
        }
    }
}

void TcpDataSource::abortSource()
{
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
}

void TcpDataSource::sendCommand(const QString &cmd)
{
    if (!isConnected()) return;
    QByteArray data = cmd.toUtf8();
    if (!data.endsWith('\n')) data.append('\n');
    m_socket->write(data);
}

bool TcpDataSource::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void TcpDataSource::onReadyRead()
{
    QByteArray data = m_socket->readAll();
    if (!data.isEmpty()) {
        emit rawDataReceived(data);
    }
}

void TcpDataSource::onSocketError(QAbstractSocket::SocketError err)
{
    Q_UNUSED(err)
    emit errorOccurred(m_socket->errorString());
}
