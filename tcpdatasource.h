#ifndef TCPDATASOURCE_H
#define TCPDATASOURCE_H

#include <QObject>
#include <QTcpSocket>
#include <QString>
#include <QByteArray>

/**
 * TCP 数据源类 — 只负责 TCP 收发，不解析协议
 */
class TcpDataSource : public QObject
{
    Q_OBJECT

public:
    explicit TcpDataSource(QObject *parent = nullptr);
    ~TcpDataSource();

    void setHost(const QString &ip, int port);
    void connectSource();
    void disconnectSource();
    void abortSource();
    void sendCommand(const QString &cmd);
    bool isConnected() const;

    QString host() const { return m_ip; }
    int     port() const { return m_port; }

signals:
    void connected();
    void disconnected();
    void rawDataReceived(const QByteArray &data);
    void errorOccurred(const QString &message);

private slots:
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError err);

private:
    QTcpSocket *m_socket = nullptr;
    QString     m_ip     = "127.0.0.1";
    int         m_port   = 9000;
};

#endif // TCPDATASOURCE_H
