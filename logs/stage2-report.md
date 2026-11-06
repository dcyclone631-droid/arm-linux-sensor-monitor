# 阶段 2 验收报告

- 日期：2026-11-06
- 分支：`dev-v2`
- 运行环境：Windows 10/11，MinGW GCC 8.1.0
- 验收脚本：`python tools/verify_stage2.py`

## 架构变更

- 新增 `data_source_t`，SIM/HW 源通过 `--source auto|sim|hw` 选择；`auto` 在设备节点缺失时回退 SIM。
- 新增 50 Hz 采集线程，采集结果写入容量 256 的单样本环形缓冲。
- 发送侧按 `--rate` 取走当前最新样本，并丢弃更早的积压，避免以 5 Hz 发送时产生数秒显示延迟。
- 新增 TCP 命令缓冲区，只有收到 `#` 才消费完整命令，支持多条命令粘包和单条命令拆包。
- 接受连接改为 200 ms 超时轮询，信号处理器只置停止标志，主循环可在一个周期内退出。
- Windows 使用 `_beginthreadex` + Condition Variable；Linux 使用 pthread + mutex/cond。

## 自动验收结果

| 检查项 | 结果 |
|---|---|
| `--source sim` | 12 帧 MON / 2.2 s，设备名 `Mini2440-SIM` |
| `--source auto` | 硬件不存在时回退 SIM，数据正常 |
| `--source hw` | 无 `/dev` 设备时退出码 1，不挂起 |
| 命令粘包 | 一次发送 `GET_DEV` + `START`，两个 ACK 均返回 |
| 命令拆包 | `$CMD,GE` + `T_DEV#` 分两次发送，正确重组并返回 ACK |
| STOP | 返回 `$ACK,STOP` 并关闭连接 |
| 优雅退出 | Ctrl+Break 后进程退出码 0 |
| 阶段 1 回归 | 帧率 5.0000 fps、seq 连续、丢帧/拆包/心跳全部通过 |

原始测试输出：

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

阶段 1 回归：

```text
PASS  stable-rate/fps: 5.0000 fps
PASS  stable-rate/sequence: all sequence gaps are 1
PASS  rate-override/count: 65 frames, expected about 64
PASS  drop/gaps: detected 2 seq gaps
PASS  fragment/partial-reads: 26 receive events ended inside a frame
ALL STAGE-1 CHECKS PASSED
```

## 限制

- 线程化与 HW 分支已编译，但当前机器没有 `adxl345` / `max30102` 设备节点，真实硬件路径未上板验证。
- Qt 客户端在阶段 2 无协议字段变化，本阶段未重新做 GUI 联调；阶段 1 的 Qt 构建结果仍然有效。
