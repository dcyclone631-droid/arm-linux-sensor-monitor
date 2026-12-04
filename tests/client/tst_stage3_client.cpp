#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QLineEdit>
#include <QLabel>
#include <QVector>

#include "mainwindow.h"
#include "protocolparser.h"

class Stage3ClientTest : public QObject
{
    Q_OBJECT

private:
    static QByteArray monFrame(int seq)
    {
        return QString(
            "$MON,%1,0.01,0.02,0.98,1.00,78,97,20000,24000,"
            "0.0,0.0,0.0,STATIC,GOOD,OK,NORMAL,12:00:00#")
            .arg(seq).toUtf8();
    }

private slots:
    void reconnectHeartbeatAndDropStats()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        QVector<QTcpSocket *> clients;
        int connectionCount = 0;
        connect(&server, &QTcpServer::newConnection, this, [&]() {
            while (server.hasPendingConnections()) {
                QTcpSocket *socket = server.nextPendingConnection();
                clients.append(socket);
                connectionCount++;
            }
        });

        MainWindow window;
        window.hide();

        QLineEdit *hostEdit = window.findChild<QLineEdit *>("hostEdit");
        QLineEdit *portEdit = window.findChild<QLineEdit *>("portEdit");
        QLabel *dropLabel = window.findChild<QLabel *>("dropStatsLabel");
        QVERIFY(hostEdit);
        QVERIFY(portEdit);
        QVERIFY(dropLabel);

        hostEdit->setText("127.0.0.1");
        portEdit->setText(QString::number(server.serverPort()));

        QVERIFY(QMetaObject::invokeMethod(&window, "onConnectClicked"));
        QTRY_COMPARE_WITH_TIMEOUT(connectionCount, 1, 3000);
        QVERIFY(!clients.isEmpty());

        QTcpSocket *first = clients.first();
        first->write(monFrame(0));
        first->write(monFrame(1));
        first->write(monFrame(4));
        first->flush();

        QTRY_VERIFY_WITH_TIMEOUT(dropLabel->text().contains("2 帧"), 2000);
        QVERIFY2(dropLabel->text().contains("40.0%"),
                 qPrintable("unexpected drop stats: " + dropLabel->text()));
        const QStringList dropParts = dropLabel->text().split(' ');
        qInfo() << "drop_frames=" << dropParts.value(0).toInt()
                << "drop_rate=" << dropParts.value(3);

        // Server-side disconnect must trigger the 3 s reconnect timer.
        QElapsedTimer reconnectTimer;
        reconnectTimer.start();
        first->disconnectFromHost();
        QTRY_VERIFY_WITH_TIMEOUT(connectionCount >= 2, 6000);
        const qint64 reconnectMs = reconnectTimer.elapsed();
        QVERIFY2(reconnectMs >= 2500 && reconnectMs <= 5000,
                 qPrintable(QString("reconnect after %1 ms").arg(reconnectMs)));
        qInfo() << "reconnect_ms=" << reconnectMs;

        // The second connection stays silent. The 6 s watchdog must abort it
        // and schedule another reconnect after 3 s.
        QElapsedTimer recoveryTimer;
        recoveryTimer.start();
        QTRY_VERIFY_WITH_TIMEOUT(connectionCount >= 3, 12000);
        const qint64 recoveryMs = recoveryTimer.elapsed();
        QVERIFY2(recoveryMs >= 8200 && recoveryMs <= 12000,
                 qPrintable(QString("heartbeat recovery after %1 ms").arg(recoveryMs)));
        qInfo() << "heartbeat_recovery_ms=" << recoveryMs;

        QVERIFY(QMetaObject::invokeMethod(&window, "onDisconnectClicked"));
    }

    // 2.8: 只接受 17/18 字段, 且帧类型必须是 MON
    void parserFieldCountStrict()
    {
        MonitorData d;
        QVERIFY(parseMonFrame(QString::fromUtf8(monFrame(1)), &d));
        QVERIFY(!parseMonFrame("$XXX,1,0.01,0.02,0.98,1.00,78,97,20000,24000,"
                               "0.0,0.0,0.0,STATIC,GOOD,OK,NORMAL,12:00:00#", &d));
        // 19 字段: 多一个字段也不能当 v2 静默接受
        QVERIFY(!parseMonFrame("$MON,1,0.01,0.02,0.98,1.00,78,97,20000,24000,"
                               "0.0,0.0,0.0,STATIC,GOOD,OK,NORMAL,12:00:00,EXTRA#", &d));
        // 16 字段: 少字段直接拒绝
        QVERIFY(!parseMonFrame("$MON,0.01,0.02,0.98,1.00,78,97,20000,24000,"
                               "0.0,0.0,0.0,STATIC,GOOD,OK,NORMAL#", &d));
    }

    // 2.3: 没有结束符的超长帧必须有上限, 清空后还能继续解析合法帧
    void parserFrameLimitResync()
    {
        ProtocolParser parser;
        QByteArray junk = "$MON," + QByteArray(2000, 'x');
        QVERIFY(parser.appendData(junk).isEmpty());
        QCOMPARE(parser.appendData(monFrame(9)).size(), 1);
    }

    // 3.5: WAIT 与 STALE 不能落成'高干扰'
    void qualityMapping()
    {
        MonitorData d;
        const QByteArray head = "$MON,1,0.01,0.02,0.98,1.00,78,97,20000,24000,"
                                "0.0,0.0,0.0,STATIC,";
        QVERIFY(parseMonFrame(QString::fromUtf8(head + "WAIT,INIT,NORMAL,12:00:00#"), &d));
        QCOMPARE(d.interference, QString::fromUtf8("\u7b49\u5f85"));
        QVERIFY(parseMonFrame(QString::fromUtf8(head + "STALE,LOST,NORMAL,12:00:00#"), &d));
        QCOMPARE(d.interference, QString::fromUtf8("\u5931\u6548"));
        QVERIFY(!d.fingerDetected);
    }
};

QTEST_MAIN(Stage3ClientTest)
#include "tst_stage3_client.moc"
