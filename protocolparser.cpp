#include "protocolparser.h"
#include "mainwindow.h"      // 引用 MonitorData 定义

// ================================================================
// ProtocolParser 实现
// ================================================================

// 单帧最大长度。协议帧最长的是 $MON（18 字段，约 150 字节），
// 512 足够覆盖正常帧；超过说明对端在发垃圾或协议不一致，必须丢。
static const int kMaxFrameBytes = 512;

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
            // 有 $ 但还没有 #，等待更多数据；但缓存必须有上限
            if (m_buffer.size() > kMaxFrameBytes) {
                int lastDollar = m_buffer.lastIndexOf('$');
                if (lastDollar > 0) {
                    // 后面还有新的 $，从最后一个重新同步
                    m_buffer.remove(0, lastDollar);
                    continue;
                }
                // 整个缓存都是一条永远不结束的帧，直接丢弃
                m_buffer.clear();
                break;
            }
            break;
        }

        if (hash - dollar + 1 > kMaxFrameBytes) {
            // 结束符在，但帧本身超长：丢弃，继续找下一个
            m_buffer.remove(0, hash + 1);
            continue;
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

    // v2: $MON,seq,ax,...,time# (18 字段)
    // v1: $MON,ax,...,time#      (17 字段, 兼容旧服务端)
    // 只接受这两种确定的字段数: ">=18" 会把任意扩展帧当 v2 静默接受
    if (fields.size() != 17 && fields.size() != 18) return false;
    if (fields.at(0) != "MON") return false;

    const bool hasSeq = (fields.size() == 18);
    const int base = hasSeq ? 2 : 1;

    bool ok = true;

    if (hasSeq) {
        out->sequence = fields[1].toUInt(&ok);
        if (!ok) return false;
        out->sequenceValid = true;
    } else {
        out->sequence = 0;
        out->sequenceValid = false;
    }

    out->ax  = fields[base + 0].toDouble(&ok);  if (!ok) return false;
    out->ay  = fields[base + 1].toDouble(&ok);  if (!ok) return false;
    out->az  = fields[base + 2].toDouble(&ok);  if (!ok) return false;
    out->acc = fields[base + 3].toDouble(&ok);  if (!ok) return false;

    out->heartRate = fields[base + 4].toInt(&ok);  if (!ok) return false;
    out->spo2      = fields[base + 5].toInt(&ok);  if (!ok) return false;
    out->red       = fields[base + 6].toInt(&ok);  if (!ok) return false;
    out->ir        = fields[base + 7].toInt(&ok);  if (!ok) return false;

    out->pitch = (float)fields[base + 8].toDouble(&ok);   if (!ok) return false;
    out->roll  = (float)fields[base + 9].toDouble(&ok);   if (!ok) return false;
    out->yaw   = (float)fields[base + 10].toDouble(&ok);  if (!ok) return false;

    // 字符串字段
    out->motionState   = fields[base + 11];
    out->ppgStatus     = fields[base + 12];
    out->contactStatus = fields[base + 13];
    out->alarmDesc     = fields[base + 14];

    // 根据 contact 设置 fingerDetected
    out->fingerDetected = (out->contactStatus == "OK");

    // 根据 quality 映射干扰等级
    // WAIT = 算法未收敛；STALE = 传感器超时未更新。二者都不能报成"高干扰"
    if (out->ppgStatus == "GOOD")       out->interference = "低";
    else if (out->ppgStatus == "MID")   out->interference = "中";
    else if (out->ppgStatus == "WAIT")  out->interference = "等待";
    else if (out->ppgStatus == "STALE") out->interference = "失效";
    else                                out->interference = "未知";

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
    out->alarmTime = fields[base + 15];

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
    // $DEV,deviceName,appVersion,firmware,sampleRate,uptime# —— 固定 6 个字段
    if (fields.size() != 6) return false;
    if (fields.at(0) != "DEV") return false;

    *deviceName = fields[1];

    bool ok = false;
    *sampleRate = fields[4].toInt(&ok);
    if (!ok) return false;
    // 采样率做范围校验: 1 Hz 到 1 kHz 之外的数字说明帧已损坏
    if (*sampleRate < 1 || *sampleRate > 1000) return false;

    return true;
}
