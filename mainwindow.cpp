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

    // 连接状态
    m_statusLabel = new QLabel("● 未连接", topBar);
    m_statusLabel->setStyleSheet("color: #ff4444; font-size: 13px;");
    topLayout->addWidget(m_statusLabel);

    // 连接按钮
    m_btnConnect = new QPushButton("连接", topBar);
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
    addSeparator();
    m_dropRateLabel = addBottomItem("丢包率:", "0%");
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

    // 设置服务器地址: 虚拟机 IP
    m_tcp->setHost("10.130.109.113", 9000);

    // 连接按钮 → 连接服务器
    connect(m_btnConnect, &QPushButton::clicked,
            this,          &MainWindow::onConnectClicked);

    // 断开按钮 → 断开服务器
    connect(m_btnDisconnect, &QPushButton::clicked,
            this,            &MainWindow::onDisconnectClicked);

    // TCP 连接成功 → 发送命令
    connect(m_tcp, &TcpDataSource::connected, this, [this]() {
        updateConnectionState(true, "connecting...");
        addEventLog("TCP 连接成功: " + m_tcp->host() + ":" + QString::number(m_tcp->port()));

        // 发送查询命令
        m_tcp->sendCommand("$CMD,GET_DEV#");
        m_tcp->sendCommand("$CMD,START#");

        // 更新按钮状态
        m_btnConnect->setEnabled(false);
        m_btnDisconnect->setEnabled(true);
    });

    // TCP 断开
    connect(m_tcp, &TcpDataSource::disconnected, this, [this]() {
        updateConnectionState(false, "已断开");
        addEventLog("TCP 连接已断开");
        clearMonitorValues();

        m_parser->reset();
        m_btnConnect->setEnabled(true);
        m_btnDisconnect->setEnabled(false);
    });

    // TCP 错误
    connect(m_tcp, &TcpDataSource::errorOccurred, this, [this](const QString &msg) {
        addEventLog("TCP 错误: " + msg);
        updateConnectionState(false, "错误");
        m_parser->reset();
        m_btnConnect->setEnabled(true);
        m_btnDisconnect->setEnabled(false);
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
    addEventLog("目标服务器: 10.130.109.113:9000");
}

MainWindow::~MainWindow()
{
    m_timer->stop();
    if (m_tcp) {
        m_tcp->disconnectSource();
    }
    delete m_parser;
    delete ui;
}

// ==================== 数据刷新接口 ====================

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

    // ---- 生理统计 ----
    m_avgHRLabel->setText(QString::number(data.avgHR) + " bpm");
    m_maxHRLabel->setText(QString::number(data.maxHR) + " bpm");
    m_minHRLabel->setText(QString::number(data.minHR) + " bpm");
    m_avgSpO2Label->setText(QString::number(data.avgSpO2) + " %");
    m_minSpO2Label->setText(QString::number(data.minSpO2) + " %");

    // ---- 网络 ----
    m_packetCountLabel->setText(QString::number(data.packetCount));
    m_dropRateLabel->setText(QString::number(data.dropRate, 'f', 1) + "%");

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
    MonitorData defaults;
    updateMonitorData(defaults);
    // 重置被 updateMonitorData 中的 fingerDetected 分支覆盖的样式
    m_hrHintLabel->setStyleSheet("font-size: 10px; color: #3a5a7a; border: none;");
    m_spo2HintLabel->setStyleSheet("font-size: 10px; color: #3a5a7a; border: none;");
    m_signalPpgLabel->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
    m_signalContactLabel->setStyleSheet("font-size: 12px; color: #5a7a9a; border: none;");
    m_signalInterfLabel->setStyleSheet("font-size: 12px; color: #eab308; border: none;");
    m_prevContact.clear();
    m_globalPacketCount = 0;
}

// ==================== TCP 对接方法 ====================

void MainWindow::handleFrame(const QString &frame)
{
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
        // 保留 packetCount 全局计数
        data.packetCount = m_globalPacketCount;
        if (parseMonFrame(frame, &data)) {
            m_globalPacketCount = data.packetCount;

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
    addEventLog("正在连接 " + m_tcp->host() + ":" + QString::number(m_tcp->port()) + " ...");
    m_tcp->connectSource();
}

void MainWindow::onDisconnectClicked()
{
    if (!m_tcp->isConnected()) {
        addEventLog("当前未连接");
        return;
    }
    addEventLog("正在断开连接...");
    m_tcp->disconnectSource();
}

