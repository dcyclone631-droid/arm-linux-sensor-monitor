# mini2440 多传感器监测系统（monitor007）

[![ci](https://github.com/dcyclone631-droid/arm-linux-sensor-monitor/actions/workflows/ci.yml/badge.svg)](https://github.com/dcyclone631-droid/arm-linux-sensor-monitor/actions/workflows/ci.yml)

基于 ARM Linux + Qt Widgets 的嵌入式数据采集链路：C 服务端读取 ADXL345 / MAX30102，经自定义 `$MON` 文本协议推送到 Qt 客户端；无硬件时自动回退模拟数据。

## 架构

```text
                    TCP :9000 / $TYPE,...,#
  Qt Widgets  <──────────────────────────────  C 服务端
  连接配置                                          │
  拆包/解析                                         ├─ data_source_t
  断线重连                                          │    ├─ SIM（数学模拟）
  心跳看门狗                                        │    └─ HW（/dev/adxl345 + /dev/max30102）
  seq 丢帧统计                                      │
                                                   ├─ 50 Hz 采集线程
                                                   └─ 单样本环形缓冲 → 5 Hz 发送侧
```

服务端采集和下发解耦：采集线程固定 50 Hz 读数据源，发送侧按 `--rate` 取最新样本。缓冲中的旧样本会被丢弃，避免发送慢时出现数秒显示延迟；需要完整波形时应改为批量帧。

## 当前能力

- `data_source_t` 统一数据源接口，支持 `--source auto|sim|hw`
- 独立 50 Hz 采集线程与发送侧单样本环形缓冲解耦，优先发送最新数据
- ADXL345 三轴加速度、Roll/Pitch 计算
- MAX30102 红光/红外采样与心率、血氧算法；`--fs` 对齐真实采样率（不给时按实测速率自动对齐一次），每 5 s 打印 `[PPG] input=`
- ADXL345 / MAX30102 独立在线状态：单个传感器超时 1~2 s 判失效，`quality=STALE`、`contact=LOST`，旧心率不再冒充当前值
- TCP `$TYPE,...,#` 文本协议
- `$MON` 递增序号与 `$HBT` 心跳帧
- 单调时钟绝对定时，支持 `--rate` / `--drop` / `--fragment` 故障注入
- 命令字整词匹配（`$CMD,NOT_STOP#` 不会触发停止），未知命令回 `$ACK,<cmd>,ERR,...`
- 命令缓冲区支持 TCP 粘包、拆包；SIGINT / SIGTERM / Ctrl+Break 优雅退出（条件变量 100 ms 超时，停止请求不会被无限等待拖住）
- Qt 客户端可配置 IP/端口，断线 3 秒自动重连
- 6 秒无任何完整帧时判定心跳超时，主动断链并进入重连流程
- 基于 `seq` 统计丢帧数与丢帧率，跳号写入事件日志
- Qt 客户端字节流拆包、`$DEV` / `$MON` / `$ACK` / `$HBT` 解析与界面刷新（兼容有/无 `seq`）
- 四路实时曲线：PPG、心率趋势、三轴加速度、加速度模值

## 目录

```text
monitor007/
├── mini_sim_server.c       # C 服务端（SIM / REAL 双模式）
├── mainwindow.*            # Qt 主窗口与 MonitorData
├── tcpdatasource.*         # TCP 收发封装
├── protocolparser.*        # 帧提取与 $MON/$DEV 解析
├── chartwidget.*           # 实时曲线控件
├── driver_demo_2440/       # ADXL345 / MAX30102 内核模块示例
├── proto/protocol.md       # 三端共享协议（v2 冻结）
├── tests/client/           # Qt 集成测试（重连/心跳/丢帧）
├── tools/                  # 阶段与最终验收脚本
├── logs/                   # 基线数据与验收记录
└── PLAN-v2.md              # 工程质量改造清单
```

## 编译与运行

### 服务端（Windows 模拟模式）

```bash
gcc mini_sim_server.c -O2 -o mini_sim_server.exe -lws2_32 -lwinmm -lm
./mini_sim_server.exe --source sim --rate 200
./mini_sim_server.exe --source auto
./mini_sim_server.exe --drop 10
./mini_sim_server.exe --fragment
./mini_sim_server.exe --source hw --fs 50   # 上板: 按实测采样率给算法
```

### 服务端（ARM Linux）

```bash
arm-linux-gcc mini_sim_server.c -O2 -o mini2440_server -lm -pthread
./mini2440_server --source auto
```

### Qt 客户端

使用 Qt 5.12 的 Desktop MinGW Kit 打开 `monitor007.pro`，构建并运行。界面顶部可编辑服务器 IP 与端口，默认 `127.0.0.1:9000`；连接成功后输入框锁定，用户主动断开后恢复编辑。

### Qt 集成测试

```bash
mkdir build-tests
cd build-tests
qmake ../tests/client/stage3_client.pro CONFIG+=release CONFIG+=console
mingw32-make -j4
./release/tst_stage3_client.exe
```

测试使用本机 `QTcpServer` 模拟服务端，验证断线重连、6 秒心跳判死和 `seq` 丢帧统计。

## 阶段 0 基线

- 采样窗口：19.9967 秒
- `$MON` 帧数：98
- 实测帧率：4.8508 帧/秒（目标 5.000，偏差 -2.98%）

详细记录见 `logs/baseline-report.md`。

## 阶段 1 验收

```bash
python tools/verify_stage1.py
```

覆盖稳定帧率、序号连续性、`--rate`、`--drop`、`--fragment` 与心跳帧。当前结果见 `logs/stage1-report.md`。

## 阶段 2 验收

```bash
python tools/verify_stage2.py
```

覆盖 SIM/AUTO/HW 数据源选择、命令粘包/拆包、命令整词匹配（非法命令不触发控制、返回 ERR）、STOP 响应、信号优雅退出（含客户端正在收数据时的退出时延），并回归阶段 1 全部协议测试。当前结果见 `logs/stage2-report.md`。

Qt 侧另有 3 个解析器用例：`$MON` 只接受 17/18 字段、超长未结束帧有上限且能重新同步、`WAIT`/`STALE` 不会显示成“高干扰”。

## 阶段 3 验收

Qt 集成测试覆盖：

- 服务器主动断开后 3 秒自动重连
- 连接保持但静默 6 秒后主动断链并重连
- `seq 0 → 1 → 4` 时统计丢失 2 帧、丢帧率 40.0%

当前结果见 `logs/stage3-report.md`，原始测试日志见 `logs/stage3-qt-test.txt`。

## 阶段 4 最终验收

```bash
python tools/final_acceptance.py
```

当前 600 秒验收结果见 `logs/acceptance-report.md`：

- 节拍精度：5.0000 fps
- `--drop 50`：6 次准确跳号
- 半帧处理：`--rate 50` + 分片注入（每帧两片、间隔 100 ms）下 600 s 重组 5492 帧、5493 次半帧读取，0 序号断裂
- 命令粘包、断线恢复、心跳超时、数据源切换：通过
- 内存稳定：600 秒内私有内存波动 0.03 MB

**八项已全部通过（均为 SIM 数据源，硬件项见末尾验收矩阵）。** 第 8 项（内存）用 `--source sim --rate 50 --fragment` 在 Linux 上跑满 7200 s：
71 230 帧、3 561 个心跳、`gaps=0`、`malformed=0`、`partial_chunks=71 230`（每帧两片全部命中），
1 434 次采样 RSS 恒为 2.62890625 MB、`rss_growth=0.0`。其余七项沿用上表的 Windows 验收记录。

口径说明：Linux 侧采的是 `/proc/<pid>/status` 的 `VmRSS`（常驻集），与 Windows 的 `PrivateUsage`
不是同一个量，**不要和上面那个 0.03 MB 直接比**；这一项的判据是“长窗内无单调增长”。

一次跑满两个内存门槛（600 s 半帧 + 7200 s 内存）：

```bash
python tools/final_acceptance.py --soak-seconds 7200
```

`logs/acceptance-report.md` 仍是 600 s 那轮的脚本输出，第 8 项标着「缩短验证」——它是生成物，
没有手改回填；7200 s 的实测数字以本节为准。

## 测试环境与验收状态

仓库里所有记录都来自 **SIM 数据源**；`--source hw` 的代码路径完整，但从未在 mini2440 上跑过。

| 验收项 | Windows SIM | Linux SIM | mini2440 + ADXL345/MAX30102 |
|---|---|---|---|
| 帧协议、序号、心跳、半帧/粘包 | 已验收 | 已验收（CI 每次 push 复跑） | **未验证** |
| 命令字匹配、错误应答、优雅退出 | 已验收 | 已验收（CI） | **未验证** |
| Qt 客户端与集成测试 | 已验收（Qt 5.12.9 / MinGW 7.3） | 未构建（无 Qt） | **未验证** |
| 600 s 半帧 + 故障注入 | 已验收 | 已验收（7200 s 一并覆盖） | **未验证** |
| 7200 s 内存长稳 | 未跑（600 s 缩短验证） | 已跑（`VmRSS`，2026-12-04） | **未验证** |
| 传感器读取 / 心率 / 血氧 | SIM 模拟值 | SIM 模拟值 | **未验证：无硬件** |

- 硬件路径（`sensors_init` / `adxl345_read` / `max30102_read_sample_nb` / `--fs` / `STALE` 状态）
  只是按 `/dev/adxl345`、`/dev/max30102` 的节点协议实现，**没有一次真实采样**。
  因此本项目**不提供**任何真实心率、血氧或加速度测量结论；`logs/` 里也没有 HW 批次。
- 心率算法的采样率系数（`--fs`，默认 100）在无硬件条件下无法标定，代码只提供
  `[PPG] input=<实测> Hz` 日志与一次自动对齐，属于“上板后自证”的设计，而非已验证结论。
- 内存口径：Windows 采 `PrivateUsage`（进程私有提交），Linux 采 `VmRSS`（常驻集），两者不可直接比较。
