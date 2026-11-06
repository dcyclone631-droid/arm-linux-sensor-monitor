# 阶段 1 验收报告

- 日期：2026-11-06
- 分支：`dev-v2`
- 运行环境：Windows 10/11，MinGW GCC 8.1.0
- 数据源：`mini_sim_server` 模拟模式
- 验收脚本：`python tools/verify_stage1.py`

## 自动验收结果

| 检查项 | 结果 |
|---|---|
| 默认 200 ms 节拍 | 5.0000 帧/秒，偏差 +0.002% |
| 序号连续性 | 所有相邻序号差值为 1 |
| 心跳帧 | 6.2 秒收到 3 帧 `$HBT` |
| `--rate 50` | 3.2 秒收到 65 帧，约 20 帧/秒 |
| `--drop 10` | 检测到 2 次序号跳跃，全部为 1 帧间隔 |
| `--fragment` | 5.2 秒重组 26 帧，观察到 27 次半帧读取，序号连续 |

原始测试输出：

```text
PASS  stable-rate/frames: 32 MON frames in 6.2 s
PASS  stable-rate/sequence: all sequence gaps are 1
PASS  stable-rate/fps: 5.0000 fps
PASS  stable-rate/heartbeat: 3 HBT frames
PASS  rate-override/count: 65 frames, expected about 64
PASS  rate-override/sequence: sequence remains contiguous
PASS  drop/gaps: detected 2 seq gaps
PASS  drop/pattern: only expected gaps are 1 or 2
PASS  fragment/frames: 26 MON frames reconstructed
PASS  fragment/sequence: all frames complete and ordered
PASS  fragment/partial-reads: 27 receive events ended inside a frame
ALL STAGE-1 CHECKS PASSED
```

## 长窗口节拍复测

- 采集窗口：19.7997 秒
- `$MON`：100 帧，序号 0–99
- 实测：5.0001 帧/秒，偏差 +0.002%
- 心跳：9 帧

## Qt 客户端编译

使用 Qt 5.12.9 Desktop MinGW Kit 完成影子构建，`build-stage1/release/monitor007.exe` 生成成功。`parseMonFrame` 已支持 18 字段 v2 格式，并保留 17 字段旧格式兼容分支。

## 结论

阶段 1 的序号、绝对定时、心跳和三种故障注入均已通过自动测试。服务端以 Windows 模拟模式验证；真实 ARM 硬件模式本轮未上板复测。
