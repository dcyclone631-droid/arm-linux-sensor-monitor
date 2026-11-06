#ifndef PROTOCOLPARSER_H
#define PROTOCOLPARSER_H

#include <QString>
#include <QList>
#include <QByteArray>

/**
 * 协议帧提取器 — 按 $ 和 # 从 TCP 字节流中提取完整帧
 *
 * 解析规则:
 *   1. 把新数据追加到 m_buffer
 *   2. 查找 $ 和 #
 *   3. 完整 $...# 提取出来
 *   4. 删除已处理部分
 *   5. 异常数据丢弃到下一个 $
 */
class ProtocolParser
{
public:
    ProtocolParser() = default;

    /**
     * @brief  追加原始数据并提取所有完整帧
     * @param  data  TCP 收到的原始字节
     * @return 提取出的完整帧列表 (保留 $ 和 #)
     */
    QList<QString> appendData(const QByteArray &data);

    /** 清空缓冲区 (断开连接时调用) */
    void reset();

private:
    QByteArray m_buffer;
};

// ---- 帧解析工具函数 ----

struct MonitorData;

/**
 * @brief  解析 $MON 帧
 * @param  frame  完整帧，格式: $MON,seq,ax,ay,az,acc,hr,spo2,red,ir,pitch,roll,yaw,motion,quality,contact,alarm,time#
 *                同时兼容阶段 0 的 17 字段格式（无 seq）
 * @param  out    输出 MonitorData
 * @return 成功返回 true
 */
bool parseMonFrame(const QString &frame, MonitorData *out);

/**
 * @brief  解析 $DEV 帧
 * @param  frame      完整帧，格式: $DEV,deviceName,appVersion,firmware,sampleRate,uptime#
 * @param  deviceName 输出设备名
 * @param  sampleRate 输出采样率
 * @return 成功返回 true
 */
bool parseDevFrame(const QString &frame,
                   QString *deviceName,
                   int     *sampleRate);

#endif // PROTOCOLPARSER_H
