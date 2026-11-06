# monitor007 通信协议

本文档是三端（模拟器、真实服务端、Qt 客户端）共享的协议基线。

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

```text
$MON,ax,ay,az,acc,hr,spo2,red,ir,pitch,roll,yaw,motion,quality,contact,alarm,time#
```

| 序号 | 字段 | 类型 | 说明 |
|---|---|---|---|
| 0 | `$MON` | string | 帧类型 |
| 1 | ax | float | X 轴加速度，单位 g |
| 2 | ay | float | Y 轴加速度，单位 g |
| 3 | az | float | Z 轴加速度，单位 g |
| 4 | acc | float | 加速度模值，单位 g |
| 5 | hr | int | 心率，bpm；无效时为 0 或 -999 |
| 6 | spo2 | int | 血氧饱和度，%；无效时为 0 或 -999 |
| 7 | red | int | 红光原始值 |
| 8 | ir | int | 红外原始值 |
| 9 | pitch | float | 俯仰角，度 |
| 10 | roll | float | 翻滚角，度 |
| 11 | yaw | float | 偏航角，度；ADXL345 无磁力计时为 0 |
| 12 | motion | string | `STATIC` / `WALK` / `RUN` |
| 13 | quality | string | `GOOD` / `MID` / `WAIT` |
| 14 | contact | string | `OK` / `LOST` / `INIT` / `NONE` |
| 15 | alarm | string | `NORMAL` / `LOW_ALARM` / `FALL_WARNING` / `HIGH_HR` / `LOW_HR` / `LOW_SPO2` |
| 16 | time | string | 本地时间 `HH:MM:SS` |

当前字段总数：17。

## 5. 命令响应帧 `$ACK`

```text
$ACK,cmd,result,message#
```

示例：

```text
$ACK,GET_DEV,OK,#
$ACK,START,OK,STREAM ALWAYS ON#
```

## 6. 兼容性约束

- 新增字段只能追加在既有字段之后，或在版本升级时同步修改三端解析器。
- 接收端遇到不认识的帧类型时应忽略并记录调试日志，不得崩溃。
- 修改 `$MON` 字段顺序或数量时，必须同步更新 `protocolparser.cpp` 与本文档。
