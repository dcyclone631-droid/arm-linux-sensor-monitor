#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "tcpdatasource.h"
#include "protocolparser.h"
#include "chartwidget.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QTextEdit>
#include <QLineEdit>
#include <QIntValidator>
#include <QTimer>
#include <QDateTime>
#include <QTime>

QFrame *MainWindow::createHeartRateCard(QWidget *parent)
{
    QFrame *card = new QFrame(parent);
    card->setStyleSheet(
        "QFrame {"
        "   background-color: #081126;"
        "   border: 1px solid #00e5ff;"
        "   border-radius: 4px;"
        "}"
    );

    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(4);

    // 标题
    QLabel *title = new QLabel("心率 (HR)", card);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("font-size: 12px; color: #00e5ff; border: none;");
    layout->addWidget(title);

    layout->addStretch();

    // 数值
    m_hrValueLabel = new QLabel("0", card);
    m_hrValueLabel->setAlignment(Qt::AlignCenter);
    m_hrValueLabel->setStyleSheet("font-size: 36px; font-weight: bold; color: #ff4444; border: none;");
    layout->addWidget(m_hrValueLabel);

    // 单位
    QLabel *unit = new QLabel("bpm", card);
    unit->setAlignment(Qt::AlignCenter);
    unit->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
    layout->addWidget(unit);

    layout->addStretch();

    // 底部提示
    m_hrHintLabel = new QLabel("手指已离开，数据已清零", card);
    m_hrHintLabel->setAlignment(Qt::AlignCenter);
    m_hrHintLabel->setStyleSheet("font-size: 10px; color: #3a5a7a; border: none;");
    layout->addWidget(m_hrHintLabel);

    return card;
}

QFrame *MainWindow::createSpo2Card(QWidget *parent)
{
    QFrame *card = new QFrame(parent);
    card->setStyleSheet(
        "QFrame {"
        "   background-color: #081126;"
        "   border: 1px solid #00e5ff;"
        "   border-radius: 4px;"
        "}"
    );

    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(4);

    // 标题
    QLabel *title = new QLabel("血氧 (SpO2)", card);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("font-size: 12px; color: #00e5ff; border: none;");
    layout->addWidget(title);

    layout->addStretch();

    // 数值
    m_spo2ValueLabel = new QLabel("0", card);
    m_spo2ValueLabel->setAlignment(Qt::AlignCenter);
    m_spo2ValueLabel->setStyleSheet("font-size: 36px; font-weight: bold; color: #3b82f6; border: none;");
    layout->addWidget(m_spo2ValueLabel);

    // 单位
    QLabel *unit = new QLabel("%", card);
    unit->setAlignment(Qt::AlignCenter);
    unit->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
    layout->addWidget(unit);

    layout->addStretch();

    // 底部提示
    m_spo2HintLabel = new QLabel("手指已离开，数据已清零", card);
    m_spo2HintLabel->setAlignment(Qt::AlignCenter);
    m_spo2HintLabel->setStyleSheet("font-size: 10px; color: #3a5a7a; border: none;");
    layout->addWidget(m_spo2HintLabel);

    return card;
}

QFrame *MainWindow::createSignalQualityCard(QWidget *parent)
{
    QFrame *card = new QFrame(parent);
    card->setStyleSheet(
        "QFrame {"
        "   background-color: #081126;"
        "   border: 1px solid #00e5ff;"
        "   border-radius: 4px;"
        "}"
    );

    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(6);

    // 标题
    QLabel *title = new QLabel("信号质量", card);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("font-size: 12px; color: #00e5ff; border: none;");
    layout->addWidget(title);

    layout->addStretch();

    // 状态行辅助函数
    auto addStatusRow = [&](const QString &label, const QString &value,
                             const QString &valueColor) -> QLabel* {
        QHBoxLayout *row = new QHBoxLayout();
        row->setSpacing(8);
        QLabel *lbl = new QLabel(label, card);
        lbl->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
        QLabel *val = new QLabel(value, card);
        val->setStyleSheet(
            QString("font-size: 12px; color: %1; border: none;").arg(valueColor));
        val->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(lbl);
        row->addStretch();
        row->addWidget(val);
        layout->addLayout(row);
        return val;
    };

    m_signalPpgLabel     = addStatusRow("PPG",  "已离开", "#5a7a9a");   // 灰色
    m_signalInterfLabel  = addStatusRow("干扰", "中",     "#eab308");    // 黄色
    m_signalContactLabel = addStatusRow("接触", "已离开", "#5a7a9a");   // 灰色

    layout->addStretch();

    return card;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // 窗口基础样式设置
    setWindowTitle("多模态传感器融合便携式监看监测系统");
    resize(1600, 900);

    // 三段布局容器
    QWidget *container = new QWidget(this);
    container->setStyleSheet(
        "QWidget {"
        "   background-color: #081126;"
        "   color: #d8e6ff;"
        "}"
    );

    QVBoxLayout *mainLayout = new QVBoxLayout(container);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // ========== 顶部栏 ==========
    QFrame *topBar = new QFrame(container);
    topBar->setFixedHeight(60);
    topBar->setObjectName("topBar");
    topBar->setStyleSheet(
        "QFrame#topBar {"
        "   background-color: #0a1628;"
        "   border-bottom: 1px solid #1a2a4a;"
        "}"
    );

    QHBoxLayout *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(16, 0, 16, 0);
    topLayout->setSpacing(12);

    // 系统标题
    QLabel *titleLabel = new QLabel("多模态传感器融合便携式监看监测系统", topBar);
    titleLabel->setStyleSheet("font-size: 16px; font-weight: bold; color: #00e5ff;");
    topLayout->addWidget(titleLabel);

    topLayout->addStretch();

    // 服务器地址与端口（可编辑，默认连接本机模拟器）
    QLabel *endpointLabel = new QLabel("服务器", topBar);
    endpointLabel->setStyleSheet("font-size: 12px; color: #5a7a9a;");
    topLayout->addWidget(endpointLabel);

    m_hostEdit = new QLineEdit("127.0.0.1", topBar);
    m_hostEdit->setObjectName("hostEdit");
    m_hostEdit->setFixedWidth(132);
    m_hostEdit->setPlaceholderText("IP 或主机名");
    m_hostEdit->setStyleSheet(
        "QLineEdit { background-color: #081126; color: #d8e6ff;"
        " border: 1px solid #1a2a4a; border-radius: 3px;"
        " padding: 5px 7px; font-size: 12px; }"
        "QLineEdit:focus { border-color: #00e5ff; }"
    );
    topLayout->addWidget(m_hostEdit);

    QLabel *portLabel = new QLabel("端口", topBar);
    portLabel->setStyleSheet("font-size: 12px; color: #5a7a9a;");
    topLayout->addWidget(portLabel);

    m_portEdit = new QLineEdit("9000", topBar);
    m_portEdit->setObjectName("portEdit");
    m_portEdit->setFixedWidth(62);
    m_portEdit->setValidator(new QIntValidator(1, 65535, m_portEdit));
    m_portEdit->setAlignment(Qt::AlignCenter);
    m_portEdit->setStyleSheet(
        "QLineEdit { background-color: #081126; color: #d8e6ff;"
        " border: 1px solid #1a2a4a; border-radius: 3px;"
        " padding: 5px 7px; font-size: 12px; }"
        "QLineEdit:focus { border-color: #00e5ff; }"
    );
    topLayout->addWidget(m_portEdit);

    // 连接状态
    m_statusLabel = new QLabel("● 未连接", topBar);
    m_statusLabel->setObjectName("statusLabel");
    m_statusLabel->setStyleSheet("color: #ff4444; font-size: 13px;");
    topLayout->addWidget(m_statusLabel);

    // 连接按钮
    m_btnConnect = new QPushButton("连接", topBar);
    m_btnConnect->setObjectName("connectButton");
    m_btnConnect->setStyleSheet(
        "QPushButton {"
        "   background-color: #22c55e; color: #ffffff;"
        "   border: none; border-radius: 4px;"
        "   padding: 6px 16px; font-size: 13px;"
        "}"
        "QPushButton:hover { background-color: #16a34a; }"
    );
    topLayout->addWidget(m_btnConnect);

    // 断开按钮
    m_btnDisconnect = new QPushButton("断开", topBar);
    m_btnDisconnect->setObjectName("disconnectButton");
    m_btnDisconnect->setEnabled(false);
    m_btnDisconnect->setStyleSheet(
        "QPushButton {"
        "   background-color: #3b82f6; color: #ffffff;"
        "   border: none; border-radius: 4px;"
        "   padding: 6px 16px; font-size: 13px;"
        "}"
        "QPushButton:hover { background-color: #2563eb; }"
        "QPushButton:disabled { background-color: #444444; color: #888888; }"
    );
    topLayout->addWidget(m_btnDisconnect);

    // 记录按钮
    QPushButton *btnRecord = new QPushButton("记录", topBar);
    btnRecord->setStyleSheet(
        "QPushButton {"
        "   background-color: #22c55e; color: #ffffff;"
        "   border: none; border-radius: 4px;"
        "   padding: 6px 16px; font-size: 13px;"
        "}"
        "QPushButton:hover { background-color: #16a34a; }"
    );
    topLayout->addWidget(btnRecord);

    // 导出数据按钮
    QPushButton *btnExport = new QPushButton("导出数据", topBar);
    btnExport->setStyleSheet(
        "QPushButton {"
        "   background-color: #a855f7; color: #ffffff;"
        "   border: none; border-radius: 4px;"
        "   padding: 6px 16px; font-size: 13px;"
        "}"
        "QPushButton:hover { background-color: #9333ea; }"
    );
    topLayout->addWidget(btnExport);

    // 设置按钮
    QPushButton *btnSettings = new QPushButton("设置", topBar);
    btnSettings->setStyleSheet(
        "QPushButton {"
        "   background-color: #6366f1; color: #ffffff;"
        "   border: none; border-radius: 4px;"
        "   padding: 6px 16px; font-size: 13px;"
        "}"
        "QPushButton:hover { background-color: #4f46e5; }"
    );
    topLayout->addWidget(btnSettings);

    topLayout->addStretch();

    // 当前时间
    m_timeLabel = new QLabel(topBar);
    m_timeLabel->setStyleSheet("color: #00e5ff; font-size: 14px;");
    topLayout->addWidget(m_timeLabel);

    // ========== 中间主体区 ==========
    QFrame *mainArea = new QFrame(container);
    mainArea->setObjectName("mainArea");
    mainArea->setStyleSheet("QFrame#mainArea { background-color: #081126; }");

    QHBoxLayout *bodyLayout = new QHBoxLayout(mainArea);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    // 左侧监测区 (70%)
    QFrame *monitorPanel = new QFrame(mainArea);
    monitorPanel->setObjectName("monitorPanel");
    monitorPanel->setStyleSheet(
        "QFrame#monitorPanel {"
        "   background-color: #0a1628;"
        "   border: 1px solid #00e5ff;"
        "}"
    );
    QVBoxLayout *monitorLayout = new QVBoxLayout(monitorPanel);
    monitorLayout->setContentsMargins(10, 10, 10, 10);
    monitorLayout->setSpacing(10);

    // ---- 生命体征区域 ----
    QFrame *vitalSignsPanel = new QFrame(monitorPanel);
    vitalSignsPanel->setObjectName("vitalSignsPanel");
    vitalSignsPanel->setFixedHeight(130);
    vitalSignsPanel->setStyleSheet(
        "QFrame#vitalSignsPanel {"
        "   background-color: #0d1b3e;"
        "   border: 1px solid #1a2a4a;"
        "   border-radius: 4px;"
        "}"
    );
    QHBoxLayout *vitalLayout = new QHBoxLayout(vitalSignsPanel);
    vitalLayout->setContentsMargins(12, 8, 12, 8);
    vitalLayout->setSpacing(12);

    vitalLayout->addWidget(createHeartRateCard(vitalSignsPanel));
    vitalLayout->addWidget(createSpo2Card(vitalSignsPanel));
    vitalLayout->addWidget(createSignalQualityCard(vitalSignsPanel));

    monitorLayout->addWidget(vitalSignsPanel);

    // ---- 图表区域 ----
    QFrame *chartPanel = new QFrame(monitorPanel);
    chartPanel->setObjectName("chartPanel");
    chartPanel->setStyleSheet(
        "QFrame#chartPanel {"
        "   background-color: #0d1b3e;"
        "   border: 1px solid #1a2a4a;"
        "   border-radius: 4px;"
        "}"
    );

    QGridLayout *chartGrid = new QGridLayout(chartPanel);
    chartGrid->setContentsMargins(8, 8, 8, 8);
    chartGrid->setSpacing(8);

    // ---- PPG 波形 ----
    m_ppgChart = new ChartWidget("PPG波形 (MAX30102)", 300, chartPanel);
    m_ppgRedCh = m_ppgChart->addChannel("RED", "#ff4444");
    m_ppgIrCh  = m_ppgChart->addChannel("IR",  "#3b82f6");
    m_ppgChart->setYRange(0, 50000, true);
    chartGrid->addWidget(m_ppgChart, 0, 0);

    // ---- 心率趋势 ----
    m_hrTrendChart = new ChartWidget("心率趋势", 300, chartPanel);
    m_hrTrendCh = m_hrTrendChart->addChannel("HR", "#ff4444");
    m_hrTrendChart->setYRange(50, 120, false);
    chartGrid->addWidget(m_hrTrendChart, 0, 1);

    // ---- 三轴加速度 ----
    m_accChart = new ChartWidget("三轴加速度 (ADXL345)", 300, chartPanel);
    m_accXch = m_accChart->addChannel("X", "#ff4444");
    m_accYch = m_accChart->addChannel("Y", "#22c55e");
    m_accZch = m_accChart->addChannel("Z", "#3b82f6");
    m_accChart->setYRange(-0.5, 1.5, false);
    chartGrid->addWidget(m_accChart, 1, 0);

    // ---- 加速度模值 ----
    m_accMagChart = new ChartWidget("加速度模值 |A|", 300, chartPanel);
    m_accMagCh = m_accMagChart->addChannel("|A|", "#eab308");
    m_accMagChart->setYRange(0.8, 1.2, false);
    chartGrid->addWidget(m_accMagChart, 1, 1);

    monitorLayout->addWidget(chartPanel, 1);

    bodyLayout->addWidget(monitorPanel, 7);

    // ========== 右侧状态区 (30%) ==========
    QFrame *rightContainer = new QFrame(mainArea);
    rightContainer->setStyleSheet("QFrame { background-color: transparent; border: none; }");

    QVBoxLayout *rightLayout = new QVBoxLayout(rightContainer);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(8);

    // ---- 状态告警面板 ----
    QFrame *statusPanel = new QFrame(rightContainer);
    statusPanel->setObjectName("statusPanel");
    statusPanel->setStyleSheet(
        "QFrame#statusPanel {"
        "   background-color: #0a1628;"
        "   border: 2px solid #eab308;"
        "}"
    );

    QVBoxLayout *statusLayout = new QVBoxLayout(statusPanel);
    statusLayout->setContentsMargins(12, 10, 12, 10);
    statusLayout->setSpacing(6);

    // 面板标题
    QLabel *statusTitle = new QLabel("状态告警", statusPanel);
    statusTitle->setAlignment(Qt::AlignCenter);
    statusTitle->setStyleSheet(
        "font-size: 14px; font-weight: bold; color: #00e5ff;"
        "border: none; padding-bottom: 4px;"
        "border-bottom: 1px solid #1a2a4a;"
    );
    statusLayout->addWidget(statusTitle);

    // 状态行辅助函数
    auto addStatusRow = [&](const QString &label, const QString &value,
                             const QString &valueColor = "#22c55e") -> QLabel* {
        QHBoxLayout *row = new QHBoxLayout();
        row->setSpacing(4);
        QLabel *lbl = new QLabel(label, statusPanel);
        lbl->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
        QLabel *val = new QLabel(value, statusPanel);
        val->setStyleSheet(
            QString("font-size: 12px; font-weight: bold; color: %1; border: none;")
                .arg(valueColor));
        row->addWidget(lbl);
        row->addStretch();
        row->addWidget(val);
        statusLayout->addLayout(row);
        return val;
    };

    // 告警信息
    m_alarmStatusLabel = addStatusRow("当前状态:", "正常",    "#22c55e");
    m_alarmLevelLabel  = addStatusRow("告警级别:", "无",      "#22c55e");
    m_alarmTimeLabel   = addStatusRow("告警时间:", "--",      "#5a7a9a");
    m_alarmDescLabel   = addStatusRow("告警描述:", "无",      "#22c55e");

    // 分隔线
    QFrame *sep1 = new QFrame(statusPanel);
    sep1->setFrameShape(QFrame::HLine);
    sep1->setStyleSheet("border: none; border-top: 1px solid #1a2a4a;");
    statusLayout->addWidget(sep1);

    // 运动状态
    m_postureLabel     = addStatusRow("当前姿态:", "--",      "#5a7a9a");
    m_motionStateLabel = addStatusRow("运动状态:", "静止",    "#22c55e");
    m_fallLabel        = addStatusRow("跌落检测:", "正常",    "#22c55e");

    // 分隔线
    QFrame *sep2 = new QFrame(statusPanel);
    sep2->setFrameShape(QFrame::HLine);
    sep2->setStyleSheet("border: none; border-top: 1px solid #1a2a4a;");
    statusLayout->addWidget(sep2);

    // 姿态角度
    m_pitchLabel = addStatusRow("Pitch:", "0.0°",      "#00e5ff");
    m_rollLabel  = addStatusRow("Roll:",  "0.0°",      "#00e5ff");
    m_yawLabel   = addStatusRow("Yaw:",   "0.0°",      "#00e5ff");

    statusLayout->addStretch();

    rightLayout->addWidget(statusPanel, 1);

    // ---- 生理统计面板 ----
    QFrame *physioPanel = new QFrame(rightContainer);
    physioPanel->setObjectName("physioPanel");
    physioPanel->setStyleSheet(
        "QFrame#physioPanel {"
        "   background-color: #0a1628;"
        "   border: 1px solid #00e5ff;"
        "}"
    );

    QVBoxLayout *physioLayout = new QVBoxLayout(physioPanel);
    physioLayout->setContentsMargins(12, 10, 12, 10);
    physioLayout->setSpacing(6);

    // 面板标题
    QLabel *physioTitle = new QLabel("生理统计", physioPanel);
    physioTitle->setAlignment(Qt::AlignCenter);
    physioTitle->setStyleSheet(
        "font-size: 14px; font-weight: bold; color: #00e5ff;"
        "border: none; padding-bottom: 4px;"
        "border-bottom: 1px solid #1a2a4a;"
    );
    physioLayout->addWidget(physioTitle);

    // 统计行辅助函数
    auto addPhysioRow = [&](const QString &label, const QString &value) -> QLabel* {
        QHBoxLayout *row = new QHBoxLayout();
        row->setSpacing(4);
        QLabel *lbl = new QLabel(label, physioPanel);
        lbl->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
        QLabel *val = new QLabel(value, physioPanel);
        val->setStyleSheet("font-size: 12px; font-weight: bold; color: #00e5ff; border: none;");
        row->addWidget(lbl);
        row->addStretch();
        row->addWidget(val);
        physioLayout->addLayout(row);
        return val;
    };

    // 生理数据
    m_avgHRLabel   = addPhysioRow("平均HR:",   "0 bpm");
    m_maxHRLabel   = addPhysioRow("最高HR:",   "0 bpm");
    m_minHRLabel   = addPhysioRow("最低HR:",   "0 bpm");
    m_avgSpO2Label = addPhysioRow("平均SpO2:", "0 %");
    m_minSpO2Label = addPhysioRow("最低SpO2:", "0 %");

    physioLayout->addStretch();

    rightLayout->addWidget(physioPanel, 1);

    // ---- 事件日志面板 ----
    QFrame *logPanel = new QFrame(rightContainer);
    logPanel->setObjectName("logPanel");
    logPanel->setStyleSheet(
        "QFrame#logPanel {"
        "   background-color: #0a1628;"
        "   border: 1px solid #00e5ff;"
        "}"
    );

    QVBoxLayout *logLayout = new QVBoxLayout(logPanel);
    logLayout->setContentsMargins(12, 10, 12, 10);
    logLayout->setSpacing(6);

    // 标题行
    QHBoxLayout *logTitleRow = new QHBoxLayout();
    QLabel *logTitle = new QLabel("事件日志", logPanel);
    logTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #00e5ff; border: none;");
    logTitleRow->addWidget(logTitle);
    logTitleRow->addStretch();

    // 导出日志按钮
    QPushButton *btnExportLog = new QPushButton("导出日志", logPanel);
    btnExportLog->setStyleSheet(
        "QPushButton {"
        "   background-color: #a855f7; color: #ffffff;"
        "   border: none; border-radius: 3px;"
        "   padding: 3px 10px; font-size: 11px;"
        "}"
        "QPushButton:hover { background-color: #9333ea; }"
    );
    logTitleRow->addWidget(btnExportLog);

    // 清除按钮
    QPushButton *btnClear = new QPushButton("清除", logPanel);
    btnClear->setStyleSheet(
        "QPushButton {"
        "   background-color: #3b82f6; color: #ffffff;"
        "   border: none; border-radius: 3px;"
        "   padding: 3px 10px; font-size: 11px;"
        "}"
        "QPushButton:hover { background-color: #2563eb; }"
    );
    logTitleRow->addWidget(btnClear);

    logLayout->addLayout(logTitleRow);

    // 日志文本框
    m_logEdit = new QTextEdit(logPanel);
    m_logEdit->setReadOnly(true);
    m_logEdit->setStyleSheet(
        "QTextEdit {"
        "   background-color: #081126;"
        "   color: #00e5ff;"
        "   border: 1px solid #1a2a4a;"
        "   border-radius: 2px;"
        "   font-size: 11px;"
        "   font-family: Consolas, monospace;"
        "}"
    );
    m_logEdit->document()->setMaximumBlockCount(500);

    // 默认日志
    m_logEdit->append("[10:23:15] MAX30102 contact detected");
    m_logEdit->append("[10:23:18] MAX30102 contact lost");

    logLayout->addWidget(m_logEdit, 1);

    rightLayout->addWidget(logPanel, 1);

    bodyLayout->addWidget(rightContainer, 3);

    // ========== 底部栏 ==========
    QFrame *bottomBar = new QFrame(container);
    bottomBar->setFixedHeight(50);
    bottomBar->setObjectName("bottomBar");
    bottomBar->setStyleSheet(
        "QFrame#bottomBar {"
        "   background-color: #0a1628;"
        "   border-top: 1px solid #1a2a4a;"
        "}"
    );

    QHBoxLayout *bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(20, 0, 20, 0);
    bottomLayout->setSpacing(0);

    auto addBottomItem = [&](const QString &label, const QString &value) -> QLabel* {
        QLabel *lbl = new QLabel(label + " ", bottomBar);
        lbl->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
        bottomLayout->addWidget(lbl);

        QLabel *val = new QLabel(value, bottomBar);
        val->setStyleSheet("font-size: 12px; font-weight: bold; color: #00e5ff; border: none;");
        bottomLayout->addWidget(val);
        return val;
    };

    auto addSeparator = [&]() {
        QFrame *sep = new QFrame(bottomBar);
        sep->setFrameShape(QFrame::VLine);
        sep->setStyleSheet("border: none; border-left: 1px solid #1a2a4a;");
        sep->setFixedHeight(20);
        bottomLayout->addWidget(sep);
        bottomLayout->addSpacing(16);
    };

    addBottomItem("当前状态:", "正常");
    addSeparator();
    m_packetCountLabel = addBottomItem("包数量:", "0");
    m_packetCountLabel->setObjectName("packetCountLabel");
    addSeparator();
    m_dropRateLabel = addBottomItem("丢包:", "0 帧 / 0.0%");
    m_dropRateLabel->setObjectName("dropStatsLabel");
    addSeparator();

    // 运行时长
    QLabel *rtLabel = new QLabel("运行时长: ", bottomBar);
    rtLabel->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
    bottomLayout->addWidget(rtLabel);
    m_runtimeLabel = new QLabel("00:00:00", bottomBar);
    m_runtimeLabel->setStyleSheet("font-size: 12px; font-weight: bold; color: #00e5ff; border: none;");
    bottomLayout->addWidget(m_runtimeLabel);

    addSeparator();
    m_systemStatusLabel = addBottomItem("系统状态:", "正常");

    addSeparator();

    // 个人信息
    auto addInfoItem = [&](const QString &label, const QString &value) {
        QLabel *lbl = new QLabel(label, bottomBar);
        lbl->setStyleSheet("font-size: 11px; color: #5a7a9a; border: none;");
        bottomLayout->addWidget(lbl);
        QLabel *val = new QLabel(value, bottomBar);
        val->setStyleSheet("font-size: 11px; color: #a0b4d0; border: none;");
        bottomLayout->addWidget(val);
    };

    addInfoItem("姓名: ", "艾金辉");
    addSeparator();
    addInfoItem("班级: ", "23010104");
    addSeparator();
    addInfoItem("专业: ", "测控技术与仪器");
    addSeparator();
    addInfoItem("学号: ", "2023030106");
    addSeparator();
    addInfoItem("制作: ", "20260705");

    bottomLayout->addStretch();

    // 版本号
    QLabel *verLabel = new QLabel("v1.0.0", bottomBar);
    verLabel->setStyleSheet("font-size: 11px; color: #3a5a7a; border: none;");
    bottomLayout->addWidget(verLabel);

    mainLayout->addWidget(topBar);
    mainLayout->addWidget(mainArea, 1);  // stretch=1，占据剩余空间
    mainLayout->addWidget(bottomBar);

    setCentralWidget(container);

    // 时间刷新定时器
    m_elapsed.start();
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        m_timeLabel->setText(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss"));

        qint64 secs = m_elapsed.elapsed() / 1000;
        int h = secs / 3600;
        int m = (secs % 3600) / 60;
        int s = secs % 60;
        m_runtimeLabel->setText(QString("%1:%2:%3")
            .arg(h, 2, 10, QChar('0'))
            .arg(m, 2, 10, QChar('0'))
            .arg(s, 2, 10, QChar('0')));
    });
    m_timer->start(1000);
    m_timeLabel->setText(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss"));

    // ==================== TCP 数据源初始化 ====================
    m_tcp    = new TcpDataSource(this);
    m_parser = new ProtocolParser();

    bool portOk = false;
    int  initialPort = m_portEdit->text().toInt(&portOk);
    if (!portOk)
        initialPort = 9000;
    m_tcp->setHost(m_hostEdit->text().trimmed(), initialPort);

    // 3 秒自动重连定时器（单次触发，失败后由错误回调重新布防）
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(3000);
    connect(m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (!m_autoReconnectEnabled || m_tcp->isConnected())
            return;

        bool ok = false;
        int port = m_portEdit->text().toInt(&ok);
        const QString host = m_hostEdit->text().trimmed();
        if (host.isEmpty() || !ok)
            return;

        m_tcp->setHost(host, port);
        updateConnectionState(false,
            QString("正在自动重连（第 %1 次）").arg(m_reconnectAttempt));
        addEventLog(QString("正在自动重连 %1:%2（第 %3 次）")
                    .arg(host).arg(port).arg(m_reconnectAttempt));
        m_btnConnect->setEnabled(false);
        m_btnDisconnect->setEnabled(true);
        setEndpointEditable(false);
        m_tcp->connectSource();
    });

    // 心跳看门狗：每 2 秒检查一次，连续 6 秒没有任何完整帧则主动断链
    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(2000);
    connect(m_heartbeatTimer, &QTimer::timeout, this, [this]() {
        if (!m_tcp->isConnected() || !m_lastFrameTimer.isValid())
            return;
        if (m_lastFrameTimer.elapsed() < 6000)
            return;

        m_heartbeatTimer->stop();
        addEventLog("链路超时：6 秒未收到任何完整帧，主动断开");
        updateConnectionState(false, "心跳超时");
        m_autoReconnectEnabled = true;
        m_tcp->abortSource();
        m_parser->reset();
        clearMonitorValues();
        m_btnConnect->setEnabled(true);
        m_btnDisconnect->setEnabled(false);
        setEndpointEditable(true);
        scheduleReconnect("心跳超时");
    });

    // 连接按钮 → 连接服务器
    connect(m_btnConnect, &QPushButton::clicked,
            this,          &MainWindow::onConnectClicked);

    // 断开按钮 → 断开服务器
    connect(m_btnDisconnect, &QPushButton::clicked,
            this,            &MainWindow::onDisconnectClicked);

    // TCP 连接成功 → 发送命令
    connect(m_tcp, &TcpDataSource::connected, this, [this]() {
        m_reconnectTimer->stop();
        m_reconnectAttempt = 0;
        m_lastFrameTimer.start();
        m_heartbeatTimer->start(2000);
        m_parser->reset();
        resetNetworkStats();

        updateConnectionState(true, "connecting...");
        addEventLog("TCP 连接成功: " + m_tcp->host() + ":" + QString::number(m_tcp->port()));

        // 发送查询命令
        m_tcp->sendCommand("$CMD,GET_DEV#");
        m_tcp->sendCommand("$CMD,START#");

        // 更新按钮与输入状态
        m_btnConnect->setEnabled(false);
        m_btnDisconnect->setEnabled(true);
        setEndpointEditable(false);
    });

    // TCP 断开
    connect(m_tcp, &TcpDataSource::disconnected, this, [this]() {
        m_heartbeatTimer->stop();
        m_lastFrameTimer.invalidate();
        updateConnectionState(false, "已断开");
        addEventLog("TCP 连接已断开");
        clearMonitorValues();

        m_parser->reset();
        m_btnConnect->setEnabled(true);
        m_btnDisconnect->setEnabled(false);
        setEndpointEditable(true);
        scheduleReconnect("TCP 连接已断开");
    });

    // TCP 错误
    connect(m_tcp, &TcpDataSource::errorOccurred, this, [this](const QString &msg) {
        m_heartbeatTimer->stop();
        m_lastFrameTimer.invalidate();
        addEventLog("TCP 错误: " + msg);
        updateConnectionState(false, "连接错误");
        m_parser->reset();
        m_btnConnect->setEnabled(true);
        m_btnDisconnect->setEnabled(false);
        setEndpointEditable(true);
        scheduleReconnect("TCP 错误");
    });

    // TCP 收到原始数据 → 解析协议帧
    connect(m_tcp, &TcpDataSource::rawDataReceived, this, [this](const QByteArray &data) {
        QList<QString> frames = m_parser->appendData(data);
        for (const QString &frame : frames) {
            handleFrame(frame);
        }
    });

    // 启动定时器后写一条初始化日志
    addEventLog("系统初始化完成，等待连接服务器...");
    addEventLog("目标服务器: " + m_hostEdit->text() + ":" + m_portEdit->text());
}

MainWindow::~MainWindow()
{
    m_autoReconnectEnabled = false;
    if (m_reconnectTimer)
        m_reconnectTimer->stop();
    if (m_heartbeatTimer)
        m_heartbeatTimer->stop();
    m_timer->stop();
    if (m_tcp) {
        m_tcp->disconnectSource();
    }
    delete m_parser;
    delete ui;
}

void MainWindow::setEndpointEditable(bool editable)
{
    if (m_hostEdit)
        m_hostEdit->setEnabled(editable);
    if (m_portEdit)
        m_portEdit->setEnabled(editable);
}

void MainWindow::resetNetworkStats()
{
    m_hasLastSeq = false;
    m_lastSeq = 0;
    m_receivedFrames = 0;
    m_droppedFrames = 0;
    if (m_packetCountLabel)
        m_packetCountLabel->setText("0");
    if (m_dropRateLabel)
        m_dropRateLabel->setText("0 帧 / 0.0%");
}

void MainWindow::scheduleReconnect(const QString &reason)
{
    if (!m_autoReconnectEnabled || m_tcp->isConnected())
        return;
    if (m_reconnectTimer->isActive())
        return;

    m_reconnectAttempt++;
    updateConnectionState(false,
        QString("3 秒后重连（第 %1 次）").arg(m_reconnectAttempt));
    addEventLog(QString("%1，3 秒后自动重连（第 %2 次）")
                .arg(reason).arg(m_reconnectAttempt));
    m_reconnectTimer->start();
}

void MainWindow::updateSequenceStats(MonitorData &data)
{
    if (data.sequenceValid) {
        if (m_hasLastSeq && data.sequence < m_lastSeq) {
            addEventLog(QString("检测到序号回退（%1 → %2），重置丢帧统计")
                        .arg(m_lastSeq).arg(data.sequence));
            m_receivedFrames = 0;
            m_droppedFrames = 0;
            m_hasLastSeq = false;
        }

        if (m_hasLastSeq && data.sequence > m_lastSeq + 1) {
            quint32 lost = data.sequence - m_lastSeq - 1;
            m_droppedFrames += lost;
            addEventLog(QString("检测到跳号：seq %1 → %2，丢失 %3 帧")
                        .arg(m_lastSeq).arg(data.sequence).arg(lost));
        }

        m_lastSeq = data.sequence;
        m_hasLastSeq = true;
    }

    m_receivedFrames++;
    const quint64 total = m_receivedFrames + m_droppedFrames;
    const double lossRate = total > 0
        ? (100.0 * static_cast<double>(m_droppedFrames) / static_cast<double>(total))
        : 0.0;

    data.packetCount = static_cast<int>(m_receivedFrames);
    data.dropRate = static_cast<float>(lossRate);

    m_packetCountLabel->setText(QString::number(m_receivedFrames));
    m_dropRateLabel->setText(QString("%1 帧 / %2%")
        .arg(m_droppedFrames)
        .arg(lossRate, 0, 'f', 1));
}

// ==================== 数据刷新接口 ====================

// 生理统计: 最近 60 s 滑动窗口，只纳入有效样本。
// 无效值(0/WAIT/STALE)不参与计算，样本不足时显示 "--"，避免把 0 当成测量值。
void MainWindow::updatePhysioStats(const MonitorData &data)
{
    const qint64 kWindowMs = 60000;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    const bool valid = data.fingerDetected
                    && data.heartRate > 0
                    && data.ppgStatus != "WAIT"
                    && data.ppgStatus != "STALE";
    if (valid) {
        PhysioSample s;
        s.ms   = now;
        s.hr   = data.heartRate;
        s.spo2 = data.spo2;
        m_physioWindow.append(s);
    }

    while (!m_physioWindow.isEmpty()
           && now - m_physioWindow.first().ms > kWindowMs) {
        m_physioWindow.removeFirst();
    }

    int hrCount = 0, hrSum = 0, hrMax = 0, hrMin = 0;
    int spCount = 0, spSum = 0, spMin = 0;
    for (int i = 0; i < m_physioWindow.size(); ++i) {
        const PhysioSample &s = m_physioWindow.at(i);
        if (s.hr > 0) {
            if (hrCount == 0 || s.hr > hrMax) hrMax = s.hr;
            if (hrCount == 0 || s.hr < hrMin) hrMin = s.hr;
            hrSum += s.hr;
            ++hrCount;
        }
        if (s.spo2 > 0) {
            if (spCount == 0 || s.spo2 < spMin) spMin = s.spo2;
            spSum += s.spo2;
            ++spCount;
        }
    }

    // 少于 3 个样本统计没有意义，按"数据不足"显示
    if (hrCount < 3) {
        m_avgHRLabel->setText("-- bpm");
        m_maxHRLabel->setText("-- bpm");
        m_minHRLabel->setText("-- bpm");
    } else {
        m_avgHRLabel->setText(QString::number(hrSum / hrCount) + " bpm");
        m_maxHRLabel->setText(QString::number(hrMax) + " bpm");
        m_minHRLabel->setText(QString::number(hrMin) + " bpm");
    }
    if (spCount < 3) {
        m_avgSpO2Label->setText("-- %");
        m_minSpO2Label->setText("-- %");
    } else {
        m_avgSpO2Label->setText(QString::number(spSum / spCount) + " %");
        m_minSpO2Label->setText(QString::number(spMin) + " %");
    }
}

void MainWindow::updateMonitorData(const MonitorData &data)
{
    // ---- 生命体征 ----
    m_hrValueLabel->setText(QString::number(data.heartRate));
    m_spo2ValueLabel->setText(QString::number(data.spo2));

    if (data.fingerDetected) {
        m_hrHintLabel->setText("手指已放置，正在监测");
        m_hrHintLabel->setStyleSheet("font-size: 10px; color: #22c55e; border: none;");
        m_spo2HintLabel->setText("手指已放置，正在监测");
        m_spo2HintLabel->setStyleSheet("font-size: 10px; color: #22c55e; border: none;");
        m_signalPpgLabel->setText("正常");
        m_signalPpgLabel->setStyleSheet("font-size: 12px; color: #22c55e; border: none;");
        m_signalContactLabel->setText("已接触");
        m_signalContactLabel->setStyleSheet("font-size: 12px; color: #22c55e; border: none;");
    } else {
        m_hrHintLabel->setText("手指已离开，数据已清零");
        m_hrHintLabel->setStyleSheet("font-size: 10px; color: #3a5a7a; border: none;");
        m_spo2HintLabel->setText("手指已离开，数据已清零");
        m_spo2HintLabel->setStyleSheet("font-size: 10px; color: #3a5a7a; border: none;");
        m_signalPpgLabel->setText("已离开");
        m_signalPpgLabel->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
        m_signalContactLabel->setText("已离开");
        m_signalContactLabel->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
    }

    // ---- 信号质量 ----
    m_signalInterfLabel->setText(data.interference);
    QString interfColor = (data.interference == "低") ? "#22c55e"
                        : (data.interference == "中") ? "#eab308"
                        : (data.interference == "等待") ? "#eab308"
                        : (data.interference == "失效") ? "#8a9bb0"
                        : "#ff4444";
    m_signalInterfLabel->setStyleSheet(
        QString("font-size: 12px; color: %1; border: none;").arg(interfColor));

    // ---- 运动与姿态 ----
    m_postureLabel->setText(data.posture);
    m_motionStateLabel->setText(data.motionState);
    m_fallLabel->setText(data.fallDetection);
    m_pitchLabel->setText(QString::number(data.pitch, 'f', 1) + "°");
    m_rollLabel->setText(QString::number(data.roll, 'f', 1) + "°");
    m_yawLabel->setText(QString::number(data.yaw, 'f', 1) + "°");

    // ---- 生理统计（最近 60 s，只统计有效值）----
    updatePhysioStats(data);

    // ---- 告警与系统 ----
    m_alarmStatusLabel->setText(data.currentStatus);
    m_alarmLevelLabel->setText(data.alarmLevel);
    m_alarmTimeLabel->setText(data.alarmTime);
    m_alarmDescLabel->setText(data.alarmDesc);
    m_systemStatusLabel->setText(data.systemStatus);

    // ---- 实时曲线 ----
    m_ppgChart->appendData(m_ppgRedCh, (double)data.red);
    m_ppgChart->appendData(m_ppgIrCh,  (double)data.ir);
    m_hrTrendChart->appendData(m_hrTrendCh, (double)data.heartRate);
    m_accChart->appendData(m_accXch, data.ax);
    m_accChart->appendData(m_accYch, data.ay);
    m_accChart->appendData(m_accZch, data.az);
    m_accMagChart->appendData(m_accMagCh, data.acc);
}

void MainWindow::updateConnectionState(bool connected, const QString &info)
{
    if (connected) {
        m_statusLabel->setText("● 已连接" + (info.isEmpty() ? "" : " - " + info));
        m_statusLabel->setStyleSheet("color: #22c55e; font-size: 13px;");
    } else {
        m_statusLabel->setText("● 未连接" + (info.isEmpty() ? "" : " - " + info));
        m_statusLabel->setStyleSheet("color: #ff4444; font-size: 13px;");
    }
}

void MainWindow::addEventLog(const QString &message)
{
    QString timestamp = QDateTime::currentDateTime().toString("[hh:mm:ss] ");
    m_logEdit->append(timestamp + message);
}

void MainWindow::clearMonitorValues()
{
    // 清空生命体征与图表，但保留网络统计，便于断线后继续查看故障数据。
    const QString packetText = m_packetCountLabel->text();
    const QString dropText = m_dropRateLabel->text();

    MonitorData defaults;
    updateMonitorData(defaults);

    m_packetCountLabel->setText(packetText);
    m_dropRateLabel->setText(dropText);

    // 重置被 updateMonitorData 中的 fingerDetected 分支覆盖的样式
    m_hrHintLabel->setStyleSheet("font-size: 10px; color: #3a5a7a; border: none;");
    m_spo2HintLabel->setStyleSheet("font-size: 10px; color: #3a5a7a; border: none;");
    m_signalPpgLabel->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
    m_signalContactLabel->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
    m_signalInterfLabel->setStyleSheet("font-size: 12px; color: #eab308; border: none;");
    m_prevContact.clear();
}

// ==================== TCP 对接方法 ====================

void MainWindow::handleFrame(const QString &frame)
{
    // 任何完整帧都代表链路仍然活跃（MON / DEV / HBT / ACK）。
    m_lastFrameTimer.restart();

    if (frame.startsWith("$DEV")) {
        QString deviceName;
        int     rate = 0;
        if (parseDevFrame(frame, &deviceName, &rate)) {
            updateConnectionState(true, deviceName);
            addEventLog("设备信息: " + deviceName + " 采样率: " + QString::number(rate) + " Hz");
        }
    }
    else if (frame.startsWith("$MON")) {
        MonitorData data;
        if (parseMonFrame(frame, &data)) {
            updateSequenceStats(data);

            // ---- contact 变化检测 ----
            if (data.contactStatus != m_prevContact) {
                if (data.contactStatus == "OK" && m_prevContact == "NONE") {
                    addEventLog("MAX30102 contact detected, start sampling");
                } else if (data.contactStatus == "NONE" && m_prevContact == "OK") {
                    addEventLog("MAX30102 contact lost, values cleared");
                    clearMonitorValues();
                    m_prevContact = data.contactStatus;
                    return;
                }
                m_prevContact = data.contactStatus;
            }

            // 如果没有手指接触，清空数值
            if (!data.fingerDetected) {
                clearMonitorValues();
                return;
            }

            updateMonitorData(data);
        }
    }
    else if (frame.startsWith("$HBT")) {
        // 心跳到达；超时检测与界面状态在阶段 3 接入
    }
    else if (frame.startsWith("$ACK")) {
        addEventLog("ACK: " + frame);
    }
    else {
        // 未知帧，记录调试日志
        addEventLog("UNKNOWN: " + frame);
    }
}

void MainWindow::onConnectClicked()
{
    if (m_tcp->isConnected()) {
        addEventLog("已经处于连接状态");
        return;
    }

    const QString host = m_hostEdit->text().trimmed();
    bool ok = false;
    const int port = m_portEdit->text().toInt(&ok);
    if (host.isEmpty() || !ok || port < 1 || port > 65535) {
        addEventLog("连接参数无效，请检查 IP 和端口");
        return;
    }

    m_autoReconnectEnabled = true;
    m_reconnectAttempt = 0;
    m_reconnectTimer->stop();
    m_tcp->setHost(host, port);
    m_parser->reset();

    clearMonitorValues();
    resetNetworkStats();

    addEventLog("正在连接 " + host + ":" + QString::number(port) + " ...");
    updateConnectionState(false, "正在连接...");
    m_btnConnect->setEnabled(false);
    m_btnDisconnect->setEnabled(true);
    setEndpointEditable(false);
    m_tcp->connectSource();
}

void MainWindow::onDisconnectClicked()
{
    m_autoReconnectEnabled = false;
    m_reconnectTimer->stop();
    m_heartbeatTimer->stop();

    if (!m_tcp->isConnected()) {
        addEventLog("已取消自动重连");
        updateConnectionState(false, "已断开");
        m_btnConnect->setEnabled(true);
        m_btnDisconnect->setEnabled(false);
        setEndpointEditable(true);
        return;
    }

    addEventLog("正在断开连接...");
    m_tcp->disconnectSource();
}

