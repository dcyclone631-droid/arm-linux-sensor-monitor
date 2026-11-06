# 阶段 4 最终验收报告

- 生成时间：2026-11-06 19:22:56
- 分支：`dev-v2`
- 环境：Windows 10/11，MinGW GCC 8.1.0，Qt 5.12.9
- 采集时长：600.0 秒
- 原始长稳目标：半帧 600 秒，内存 7200 秒
- 验收结论：7 项完整通过，第 8 项为缩短验证。

## 八项验收

| # | 检查项 | 实测 | 结论 |
|---|---|---|---|
| 1 | 节拍精度 | 5.0000 fps | PASS |
| 2 | `--drop 50` 丢帧检测 | 6 次跳号，共 296 帧 | PASS |
| 3 | `--fragment` 半帧处理 | 5492 帧重组，5493 次半帧读取，0 次序号断裂 | PASS |
| 4 | 命令粘包 | 阶段 2 自动测试 | PASS |
| 5 | 断线恢复 | 3049 ms | PASS |
| 6 | 心跳超时 | 9057 ms | PASS |
| 7 | 数据源切换 | SIM/AUTO/HW 检查 | PASS |
| 8 | 内存稳定 | 私有内存 1.7–1.8 MB，波动 0.0 MB | PASS（缩短验证） |

> 说明：第 8 项需跑满 7200 秒。本轮为缩短时长验证，不将对应项目标记为完整通过。


## 阶段 1 原始输出

```text
PASS  stable-rate/frames: 32 MON frames in 6.2 s
PASS  stable-rate/sequence: all sequence gaps are 1
PASS  stable-rate/fps: 5.0000 fps
PASS  stable-rate/heartbeat: 2 HBT frames
PASS  rate-override/count: 65 frames, expected about 64
PASS  rate-override/sequence: sequence remains contiguous
PASS  drop/gaps: detected 3 seq gaps
PASS  drop/pattern: only expected gaps are 1 or 2
PASS  fragment/frames: 26 MON frames reconstructed
PASS  fragment/sequence: all frames complete and ordered
PASS  fragment/partial-reads: 26 receive events ended inside a frame
ALL STAGE-1 CHECKS PASSED
```

## 阶段 2 原始输出

```text
PASS  source-sim/frames: 12 MON frames
PASS  source-sim/device: device=$DEV,Mini2440-SIM,v1.0.0,v1.2.4-sim,50,00:00:01#
PASS  source-auto/frames: 12 MON frames
PASS  source-auto/device: device=$DEV,Mini2440-SIM,v1.0.0,v1.2.4-sim,50,00:00:01#
PASS  source-hw/fail-fast: exit code 1
PASS  commands-sticky/get_dev: GET_DEV ACK received
PASS  commands-sticky/start: START ACK received
PASS  commands-split/get_dev: split command reassembled
PASS  stop/ack: STOP ACK received
PASS  shutdown/graceful: exit code 0
ALL STAGE-2 CHECKS PASSED
```

## Qt 集成测试输出

```text
********* Start testing of Stage3ClientTest *********
Config: Using QtTest library 5.12.9, Qt 5.12.9 (x86_64-little_endian-llp64 shared (dynamic) release build; by GCC 7.3.0)
PASS   : Stage3ClientTest::initTestCase()
QINFO  : Stage3ClientTest::reconnectHeartbeatAndDropStats() drop_frames= 2 drop_rate= "40.0%"
QINFO  : Stage3ClientTest::reconnectHeartbeatAndDropStats() reconnect_ms= 3049
QINFO  : Stage3ClientTest::reconnectHeartbeatAndDropStats() heartbeat_recovery_ms= 9057
PASS   : Stage3ClientTest::reconnectHeartbeatAndDropStats()
PASS   : Stage3ClientTest::cleanupTestCase()
Totals: 3 passed, 0 failed, 0 skipped, 0 blacklisted, 12652ms
********* Finished testing of Stage3ClientTest *********
```

## drop 50 检查数据

```text
{'frames': 296, 'gaps': [(49, 51, 2), (99, 101, 2), (149, 151, 2), (199, 201, 2), (249, 251, 2), (299, 301, 2)], 'expected': True, 'malformed': 0}
```

## Soak 检查数据

```text
{'seconds': 600.037146300001, 'mon': 5492, 'hbt': 288, 'malformed': 0, 'partial_chunks': 5493, 'gaps': 0, 'rss_min': 1.7265625, 'rss_max': 1.7578125, 'rss_growth': 0.03125, 'rss_samples': 114}
```
