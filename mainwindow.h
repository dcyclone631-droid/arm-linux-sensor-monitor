#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QElapsedTimer>
#include <QString>
#include <QVector>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class QLabel;
class QTimer;
class QFrame;
class QTextEdit;
class QPushButton;
class QLineEdit;
class TcpDataSource;
class ProtocolParser;
class ChartWidget;

// 监控数据结构体，用于统一传递各传感器数据
struct MonitorData
{
    // 加速度原始值
    double ax = 0.0;
    double ay = 0.0;
    double az = 0.0;
    double acc = 0.0;

    // 生命体征
    int heartRate = 0;
    int spo2 = 0;
    bool fingerDetected = false;

    // PPG 原始值
    int red = 0;
    int ir = 0;

    // 信号质量
    QString ppgStatus = "已离开";
    QString interference = "中";
    QString contactStatus = "已离开";

    // 运动与姿态
    QString posture = "--";
    QString motionState = "静止";
    QString fallDetection = "正常";
    float pitch = 0.0f;
    float roll = 0.0f;
    float yaw = 0.0f;

    // 网络
    quint32 sequence = 0;
    bool sequenceValid = false;
    int packetCount = 0;
    float dropRate = 0.0f;

    // 告警与系统
    QString currentStatus = "正常";
    QString alarmLevel = "无";
    QString alarmTime = "--";
    QString alarmDesc = "无";
    QString systemStatus = "正常";
};

// 生理统计窗口的单个样本 (只收有效值)
struct PhysioSample
{
    qint64 ms = 0;
    int hr = 0;
    int spo2 = 0;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

    // ---- 数据刷新接口 ----
    void updateMonitorData(const MonitorData &data);
    void updateConnectionState(bool connected, const QString &info = QString());
    void addEventLog(const QString &message);
    void clearMonitorValues();

private slots:
    void handleFrame(const QString &frame);
    void onConnectClicked();
    void onDisconnectClicked();

private:
    QFrame *createHeartRateCard(QWidget *parent);
    QFrame *createSpo2Card(QWidget *parent);
    QFrame *createSignalQualityCard(QWidget *parent);

    void resetNetworkStats();
    void scheduleReconnect(const QString &reason);
    void updateSequenceStats(MonitorData &data);
    void updatePhysioStats(const MonitorData &data);
    void setEndpointEditable(bool editable);

    Ui::MainWindow *ui;

    // 顶部栏
    QLabel *m_timeLabel = nullptr;
    QLabel *m_statusLabel = nullptr;

    // 底部栏
    QLabel *m_runtimeLabel = nullptr;
    QLabel *m_packetCountLabel = nullptr;
    QLabel *m_dropRateLabel = nullptr;
    QLabel *m_systemStatusLabel = nullptr;

    // 生命体征卡片
    QLabel *m_hrValueLabel = nullptr;
    QLabel *m_hrHintLabel = nullptr;
    QLabel *m_spo2ValueLabel = nullptr;
    QLabel *m_spo2HintLabel = nullptr;
    QLabel *m_signalPpgLabel = nullptr;
    QLabel *m_signalInterfLabel = nullptr;
    QLabel *m_signalContactLabel = nullptr;

    // 状态告警面板
    QLabel *m_alarmStatusLabel = nullptr;
    QLabel *m_alarmLevelLabel = nullptr;
    QLabel *m_alarmTimeLabel = nullptr;
    QLabel *m_alarmDescLabel = nullptr;
    QLabel *m_postureLabel = nullptr;
    QLabel *m_motionStateLabel = nullptr;
    QLabel *m_fallLabel = nullptr;
    QLabel *m_pitchLabel = nullptr;
    QLabel *m_rollLabel = nullptr;
    QLabel *m_yawLabel = nullptr;

    // 生理统计面板
    QLabel *m_avgHRLabel = nullptr;
    QLabel *m_maxHRLabel = nullptr;
    QLabel *m_minHRLabel = nullptr;
    QLabel *m_avgSpO2Label = nullptr;
    QLabel *m_minSpO2Label = nullptr;
    QVector<PhysioSample> m_physioWindow;   // 最近 60 s 的有效样本

    // 事件日志
    QTextEdit *m_logEdit = nullptr;

    // 定时器
    QTimer *m_timer = nullptr;
    QElapsedTimer m_elapsed;

    // TCP 数据源
    TcpDataSource *m_tcp = nullptr;

    // 协议解析器
    ProtocolParser *m_parser = nullptr;

    // 顶部连接参数与按钮
    QLineEdit   *m_hostEdit      = nullptr;
    QLineEdit   *m_portEdit      = nullptr;
    QPushButton *m_btnConnect    = nullptr;
    QPushButton *m_btnDisconnect = nullptr;

    // 自动重连与心跳看门狗
    QTimer *m_reconnectTimer = nullptr;
    QTimer *m_heartbeatTimer = nullptr;
    QElapsedTimer m_lastFrameTimer;
    bool m_autoReconnectEnabled = false;
    int  m_reconnectAttempt = 0;

    // 上一帧接触状态 (防重复日志)
    QString m_prevContact;

    // 基于 seq 的丢帧统计
    bool m_hasLastSeq = false;
    quint32 m_lastSeq = 0;
    quint64 m_receivedFrames = 0;
    quint64 m_droppedFrames = 0;

    // ---- 图表控件 ----
    ChartWidget *m_ppgChart     = nullptr;  // PPG波形
    ChartWidget *m_hrTrendChart = nullptr;  // 心率趋势
    ChartWidget *m_accChart     = nullptr;  // 三轴加速度
    ChartWidget *m_accMagChart  = nullptr;  // 加速度模值

    // 图表通道索引
    int m_ppgRedCh = 0, m_ppgIrCh = 1;
    int m_hrTrendCh = 0;
    int m_accXch = 0, m_accYch = 1, m_accZch = 2;
    int m_accMagCh = 0;
};

#endif // MAINWINDOW_H
