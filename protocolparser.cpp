#include "protocolparser.h"
#include "mainwindow.h"      // 引用 MonitorData 定义

// ================================================================
// ProtocolParser 实现
// ================================================================

QList<QString> ProtocolParser::appendData(const QByteArray &data)
{
    QList<QString> frames;
    m_buffer.append(data);

    while (true) {
        int dollar = m_buffer.indexOf('$');
        if (dollar < 0) {
            // 没有 $，清空缓冲区
            m_buffer.clear();
            break;
        }

        // 丢弃 $ 之前的异常数据
        if (dollar > 0) {
            m_buffer.remove(0, dollar);
            dollar = 0;
        }

        int hash = m_buffer.indexOf('#', dollar + 1);
        if (hash < 0) {
            // 有 $ 但还没有 #，等待更多数据
            break;
        }

        // 提取完整帧 (包含 $ 和 #)
        QByteArray frameBytes = m_buffer.mid(dollar, hash - dollar + 1);
        m_buffer.remove(0, hash + 1);

        QString frame = QString::fromUtf8(frameBytes);
        if (!frame.isEmpty()) {
            frames.append(frame);
        }
    }

    return frames;
}

void ProtocolParser::reset()
{
    m_buffer.clear();
}

// ================================================================
// parseMonFrame — 解析 $MON 帧到 MonitorData
// ================================================================

bool parseMonFrame(const QString &frame, MonitorData *out)
{
    if (!out) return false;

    // 去掉 $ 和 #
    QString body = frame;
    if (body.startsWith('$')) body.remove(0, 1);
    if (body.endsWith('#'))   body.chop(1);

    // 按逗号分割
    QStringList fields = body.split(',');
    if (fields.size() < 17) return false;

    // 序号  字段      含义
    //  0   $MON     帧类型 (已删除)
    //  1   ax       X 轴加速度
    //  2   ay       Y 轴加速度
    //  3   az       Z 轴加速度
    //  4   acc      加速度模值
    //  5   hr       心率
    //  6   spo2     血氧
    //  7   red      红光原始值
    //  8   ir       红外原始值
    //  9   pitch    俯仰角
    // 10   roll     翻滚角
    // 11   yaw      偏航角
    // 12   motion   运动状态
    // 13   quality  信号质量
    // 14   contact  接触状态
    // 15   alarm    告警状态
    // 16   time     时间

    bool ok = true;

    out->ax  = fields[1].toDouble(&ok);  if (!ok) return false;
    out->ay  = fields[2].toDouble(&ok);  if (!ok) return false;
    out->az  = fields[3].toDouble(&ok);  if (!ok) return false;
    out->acc = fields[4].toDouble(&ok);  if (!ok) return false;

    out->heartRate = fields[5].toInt(&ok);  if (!ok) return false;
    out->spo2      = fields[6].toInt(&ok);  if (!ok) return false;
    out->red       = fields[7].toInt(&ok);  if (!ok) return false;
    out->ir        = fields[8].toInt(&ok);  if (!ok) return false;

    out->pitch = (float)fields[9].toDouble(&ok);   if (!ok) return false;
    out->roll  = (float)fields[10].toDouble(&ok);  if (!ok) return false;
    out->yaw   = (float)fields[11].toDouble(&ok);  if (!ok) return false;

    // 字符串字段
    out->motionState   = fields[12];
    out->ppgStatus     = fields[13];
    out->contactStatus = fields[14];
    out->alarmDesc     = fields[15];

    // 根据 contact 设置 fingerDetected
    out->fingerDetected = (out->contactStatus == "OK");

    // 根据 quality 映射干扰等级
    if (out->ppgStatus == "GOOD")      out->interference = "低";
    else if (out->ppgStatus == "MID")  out->interference = "中";
    else                               out->interference = "高";

    // 告警级别映射
    if (out->alarmDesc == "NORMAL")           out->alarmLevel = "无";
    else if (out->alarmDesc == "LOW_ALARM")   out->alarmLevel = "低";
    else if (out->alarmDesc == "FALL_WARNING") out->alarmLevel = "中";
    else                                       out->alarmLevel = "高";

    // 运动状态 → 姿态
    if (out->motionState == "STATIC")   out->posture = "静止";
    else if (out->motionState == "WALK") out->posture = "行走";
    else if (out->motionState == "RUN")  out->posture = "跑步";
    else                                 out->posture = out->motionState;

    // 时间
    out->alarmTime = fields[16];

    // 网络统计 (每条 $MON 计数一次)
    out->packetCount += 1;

    // 系统状态
    out->currentStatus = "正常";
    out->systemStatus  = "正常";
    if (out->alarmLevel != "无") {
        out->currentStatus = "告警";
    }

    return true;
}

// ================================================================
// parseDevFrame — 解析 $DEV 帧
// ================================================================

bool parseDevFrame(const QString &frame,
                   QString *deviceName,
                   int     *sampleRate)
{
    if (!deviceName || !sampleRate) return false;

    QString body = frame;
    if (body.startsWith('$')) body.remove(0, 1);
    if (body.endsWith('#'))   body.chop(1);

    QStringList fields = body.split(',');
    if (fields.size() < 6) return false;

    // $DEV,deviceName,appVersion,firmware,sampleRate,uptime#
    *deviceName = fields[1];

    bool ok = false;
    *sampleRate = fields[4].toInt(&ok);
    if (!ok) return false;

    return true;
}
