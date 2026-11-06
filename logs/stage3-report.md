# 阶段 3 验收报告

- 日期：2026-11-06
- 分支：`dev-v2`
- 环境：Windows 10/11，Qt 5.12.9 Desktop MinGW
- 测试程序：`tests/client/tst_stage3_client.cpp`
- 原始日志：`logs/stage3-qt-test.txt`

## 实现内容

- 顶部新增服务器 IP / 端口输入框，默认 `127.0.0.1:9000`；连接期间锁定，主动断开后恢复。
- 服务器断开或连接错误后，3 秒自动重连；主动点击“断开”会取消重连。
- 每 2 秒检查一次链路活跃时间，超过 6 秒没有收到任何完整帧则主动 abort，并进入重连流程。
- `$DEV`、`$MON`、`$HBT`、`$ACK` 任一完整帧都会刷新活跃时间。
- 基于 `$MON.seq` 统计接收帧数、丢失帧数与丢帧率；跳号写入事件日志。
- 断线清空生命体征和曲线，但保留本次连接的丢帧统计，便于排查问题。

## 集成测试方法

测试程序在进程内启动 `QTcpServer`，创建隐藏的 `MainWindow` 并通过界面同一路径发起连接：

1. 首个连接建立后发送 `seq=0,1,4` 三帧 `$MON`。
2. 校验界面显示丢失 2 帧、丢帧率 40.0%。
3. 服务端关闭首个连接，测量并断言 2.5–5.0 秒内出现第二个连接。
4. 第二个连接保持静默，不下发任何帧。
5. 测量并断言 8.2–12.0 秒内出现第三个连接（6 秒判死 + 3 秒重连）。

## 结果

```text
PASS   : Stage3ClientTest::initTestCase()
QINFO  : Stage3ClientTest::reconnectHeartbeatAndDropStats() drop_stats= 2 帧 / 40.0%
QINFO  : Stage3ClientTest::reconnectHeartbeatAndDropStats() reconnect_ms= 3049
QINFO  : Stage3ClientTest::reconnectHeartbeatAndDropStats() heartbeat_recovery_ms= 9084
PASS   : Stage3ClientTest::reconnectHeartbeatAndDropStats()
PASS   : Stage3ClientTest::cleanupTestCase()
Totals: 3 passed, 0 failed, 0 skipped, 0 blacklisted, 12847ms
```

- 服务器断开后实测 **3049 ms** 重连。
- 静默连接实测 **9084 ms** 恢复（6 秒判死 + 3 秒重连）。
- `seq 0 → 1 → 4` 实测显示 **2 帧 / 40.0%**。
- 连接次数断言结果：`1 → 2 → 3`，证明两类重连均真实发生。

## 回归

Qt 客户端构建成功，阶段 1 / 阶段 2 服务端自动验收重新执行后全部通过：

- 阶段 1：稳定 5.0000 fps、seq 连续、丢帧/拆包/心跳检查通过
- 阶段 2：SIM/AUTO/HW 选择、命令粘包/拆包、STOP 与优雅退出通过

## 限制

- 集成测试使用本机假服务器，不覆盖真实 ARM 板卡网络抖动。
- 测试窗口隐藏运行，未做人工视觉验收；控件布局仍建议启动客户端目视确认一次。
