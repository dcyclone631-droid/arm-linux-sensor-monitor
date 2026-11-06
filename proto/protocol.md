# monitor007 通信协议

- 协议版本：v2
- 状态：冻结（阶段 4）
- 本文档是三端（模拟器、真实服务端、Qt 客户端）共享的唯一协议基线。

## 版本记录

| 版本 | 变更 |
|---|---|
| v1 | 17 字段 `$MON`，无序号，无心跳 |
| v2 | `$MON` 增加 `seq`（18 字段）；新增 `$HBT` 心跳；客户端兼容 v1 17 字段输入 |

## 1. 传输方式

- 传输层：TCP
- 监听地址：`0.0.0.0:9000`
- 字符编码：UTF-8 / ASCII
- 帧格式：`$TYPE,field1,field2,...#`
- 帧以 `$` 开始、以 `#` 结束，字段使用英文逗号分隔
- TCP 是字节流，接收端必须自行处理半帧、粘包和多帧连收

## 2. 命令帧（客户端 → 服务端）

```text
$CMD,GET_DEV#
$CMD,START#
$CMD,STOP#
$CMD,MODE#
```

## 3. 设备信息帧 `$DEV`

```text
$DEV,deviceName,appVersion,firmware,sampleRate,uptime#
```

| 序号 | 字段 | 示例 | 说明 |
|---|---|---|---|
| 0 | `$DEV` | `$DEV` | 帧类型 |
| 1 | deviceName | `Mini2440-SIM` | 模拟源或真实设备名 |
| 2 | appVersion | `v1.0.0` | 应用版本 |
| 3 | firmware | `v1.2.4-sim` | 固件/服务端版本 |
| 4 | sampleRate | `50` | 传感器采样率，单位 Hz |
| 5 | uptime | `00:00:01` | 服务端运行时间 |

## 4. 监测数据帧 `$MON`

v2 格式：

```text
$MON,seq,ax,ay,az,acc,hr,spo2,red,ir,pitch,roll,yaw,motion,quality,contact,alarm,time#
```

| 序号 | 字段 | 类型 | 说明 |
|---|---|---|---|
| 0 | `$MON` | string | 帧类型 |
| 1 | seq | uint | 单调递增序号，每生成一帧加 1；被 `--drop` 丢弃的帧同样占用序号 |
| 2 | ax | float | X 轴加速度，单位 g |
| 3 | ay | float | Y 轴加速度，单位 g |
| 4 | az | float | Z 轴加速度，单位 g |
| 5 | acc | float | 加速度模值，单位 g |
| 6 | hr | int | 心率，bpm；无效时为 0 或 -999 |
| 7 | spo2 | int | 血氧饱和度，%；无效时为 0 或 -999 |
| 8 | red | int | 红光原始值 |
| 9 | ir | int | 红外原始值 |
| 10 | pitch | float | 俯仰角，度 |
| 11 | roll | float | 翻滚角，度 |
| 12 | yaw | float | 偏航角，度；ADXL345 无磁力计时为 0 |
| 13 | motion | string | `STATIC` / `WALK` / `RUN` |
| 14 | quality | string | `GOOD` / `MID` / `WAIT` |
| 15 | contact | string | `OK` / `LOST` / `INIT` / `NONE` |
| 16 | alarm | string | `NORMAL` / `LOW_ALARM` / `FALL_WARNING` / `HIGH_HR` / `LOW_HR` / `LOW_SPO2` |
| 17 | time | string | 本地时间 `HH:MM:SS` |

v2 字段总数：18。

Qt 客户端同时兼容阶段 0 的 17 字段格式（`$MON,ax,...,time#`）；有 18 个字段时按 v2 解析，否则按 v1 解析。

## 5. 命令响应帧 `$ACK`

```text
$ACK,cmd,result,message#
```

示例：

```text
$ACK,GET_DEV,OK,#
$ACK,START,OK,STREAM ALWAYS ON#
```

## 6. 心跳帧 `$HBT`

```text
$HBT,uptime#
```

| 序号 | 字段 | 类型 | 说明 |
|---|---|---|---|
| 0 | `$HBT` | string | 帧类型 |
| 1 | uptime | int | 服务端进程运行秒数 |

服务端每 2 秒发送一次。心跳用于判断“TCP 连接仍在、但对端停止响应”的隐性故障；客户端收到后刷新链路活跃时间，不写入事件日志。Qt 客户端每 2 秒检查一次，连续 6 秒未收到任何完整帧时主动断链，并在 3 秒后重连。

## 7. 模拟器运行选项

| 参数 | 作用 |
|---|---|
| `--source auto\|sim\|hw` | 选择数据源；`auto` 优先硬件，设备节点缺失时回退 SIM |
| `--rate R` | 修改 `$MON` 下发周期为 R 毫秒，默认 200 |
| `--drop N` | 每 N 帧丢弃 1 帧；序号继续递增，接收端可观察到跳号 |
| `--fragment` | 将 `$MON` 拆成两次 `send`，中间间隔 100 ms，用于验证半帧缓存 |
| `--help` | 打印命令行帮助 |

采集线程固定以 50 Hz 读取数据源；发送侧按 `--rate` 取最新样本。缓冲中更旧的样本会被丢弃，因此 `$MON` 序号只表示发送帧序号，不表示采集样本序号。

## 8. 兼容性约束

- 新增字段只能追加在既有字段之后，或在版本升级时同步修改三端解析器。
- 接收端遇到不认识的帧类型时应忽略并记录调试日志，不得崩溃。
- 修改 `$MON` 字段顺序或数量时，必须同步更新 `protocolparser.cpp` 与本文档。
- 故障注入只作用于 `$MON`，不影响 `$DEV`、`$ACK` 和 `$HBT`。
