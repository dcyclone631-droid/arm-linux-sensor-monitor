#!/usr/bin/env python3
"""Final acceptance runner for monitor007 v2.

Runs the stage-1/stage-2 protocol suites, the Qt resilience test, a
--drop 50 check, and a fragment/memory soak. Long-duration gates are
reported as scaled when the configured soak is shorter than the target.

    python tools/final_acceptance.py                    # 默认 --soak-seconds 180, 只做快速回归
    python tools/final_acceptance.py --soak-seconds 7200  # 完整长稳(同时覆盖 600 s 半帧门槛)
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wintypes
import datetime as dt
import json
import os
import pathlib
import re
import socket
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
SERVER = ROOT / "mini_sim_server.exe"
HOST = "127.0.0.1"
PORT = 9000
QT_TEST = ROOT / "build-tests" / "release" / "tst_stage3_client.exe"
QT_BIN = pathlib.Path("D:/qt/5.12.9/mingw73_64/bin")
TARGET_FRAGMENT_SECONDS = 600
TARGET_MEMORY_SECONDS = 7200


class ProcessMemoryCountersEx(ctypes.Structure):
    _fields_ = [
        ("cb", wintypes.DWORD),
        ("PageFaultCount", wintypes.DWORD),
        ("PeakWorkingSetSize", ctypes.c_size_t),
        ("WorkingSetSize", ctypes.c_size_t),
        ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
        ("QuotaPagedPoolUsage", ctypes.c_size_t),
        ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
        ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
        ("PagefileUsage", ctypes.c_size_t),
        ("PeakPagefileUsage", ctypes.c_size_t),
        ("PrivateUsage", ctypes.c_size_t),
    ]


def process_private_mb(pid: int) -> float | None:
    if os.name == "nt":
        PROCESS_QUERY_INFORMATION = 0x0400
        PROCESS_VM_READ = 0x0010
        handle = ctypes.windll.kernel32.OpenProcess(
            PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
        if not handle:
            return None
        try:
            counters = ProcessMemoryCountersEx()
            counters.cb = ctypes.sizeof(counters)
            ok = ctypes.windll.psapi.GetProcessMemoryInfo(
                handle, ctypes.byref(counters), counters.cb)
            if not ok:
                return None
            return counters.PrivateUsage / (1024.0 * 1024.0)
        finally:
            ctypes.windll.kernel32.CloseHandle(handle)

    try:
        status = pathlib.Path(f"/proc/{pid}/status").read_text(encoding="utf-8")
        match = re.search(r"^VmRSS:\s+(\d+)\s+kB", status, re.MULTILINE)
        if match:
            return int(match.group(1)) / 1024.0
    except OSError:
        pass
    return None


def wait_for_port(timeout_s: float = 3.0) -> None:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        try:
            probe = socket.create_connection((HOST, PORT), timeout=0.2)
            probe.close()
            time.sleep(0.15)
            return
        except OSError:
            time.sleep(0.05)
    raise RuntimeError("server did not listen on port 9000")


def stop_process(process: subprocess.Popen) -> None:
    if process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=2)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=2)
    time.sleep(0.15)


def run_command(command: list[str], cwd: pathlib.Path, timeout: int = 90,
                env: dict | None = None) -> subprocess.CompletedProcess:
    return subprocess.run(
        command,
        cwd=str(cwd),
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
        env=env,
    )


def capture_monotonic(args: list[str], seconds: int,
                      sample_rss: bool = False) -> dict:
    process = subprocess.Popen(
        [str(SERVER), *args],
        cwd=str(ROOT),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    rss_samples: list[tuple[float, float]] = []
    mon_sequences: list[int] = []
    malformed = 0
    partial_chunks = 0
    hbt_frames = 0
    frame_count = 0

    try:
        wait_for_port()
        sock = socket.create_connection((HOST, PORT), timeout=2.0)
        sock.settimeout(0.15)
        buf = bytearray()
        start = time.monotonic()
        next_rss = 0.0

        while time.monotonic() - start < seconds:
            now = time.monotonic()
            if sample_rss and now - start >= next_rss:
                mb = process_private_mb(process.pid)
                if mb is not None:
                    rss_samples.append((now - start, mb))
                next_rss += 5.0

            try:
                chunk = sock.recv(65536)
            except socket.timeout:
                continue
            if not chunk:
                break
            if chunk.rfind(b"$") > chunk.rfind(b"#"):
                partial_chunks += 1
            buf.extend(chunk)

            while True:
                start_pos = buf.find(b"$")
                if start_pos < 0:
                    buf.clear()
                    break
                end_pos = buf.find(b"#", start_pos)
                if end_pos < 0:
                    del buf[:start_pos]
                    break
                frame = bytes(buf[start_pos:end_pos + 1])
                del buf[:end_pos + 1]
                frame_count += 1
                fields = frame.decode("ascii", errors="replace").split(",")
                if fields[0] == "$MON":
                    if len(fields) != 18:
                        malformed += 1
                    else:
                        mon_sequences.append(int(fields[1]))
                elif fields[0] == "$HBT":
                    hbt_frames += 1

        sock.close()
        return {
            "seconds": time.monotonic() - start,
            "mon": mon_sequences,
            "hbt": hbt_frames,
            "frames": frame_count,
            "malformed": malformed,
            "partial_chunks": partial_chunks,
            "rss": rss_samples,
        }
    finally:
        stop_process(process)


def analyze_drop50() -> dict:
    result = capture_monotonic(
        ["--source", "sim", "--rate", "50", "--drop", "50"], 15)
    sequences = result["mon"]
    gaps = [(a, b, b - a) for a, b in zip(sequences, sequences[1:]) if b != a + 1]
    expected = (
        len(gaps) >= 3
        and all(gap == 2 and current % 50 == 1 for _, current, gap in gaps)
        and result["malformed"] == 0
    )
    return {
        "frames": len(sequences),
        "gaps": gaps,
        "expected": expected,
        "malformed": result["malformed"],
    }


def analyze_soak(seconds: int) -> dict:
    result = capture_monotonic(
        ["--source", "sim", "--rate", "50", "--fragment"], seconds, sample_rss=True)
    sequences = result["mon"]
    gaps = sum(1 for a, b in zip(sequences, sequences[1:]) if b != a + 1)
    rss = result["rss"]
    post_warmup = [mb for elapsed, mb in rss if elapsed >= min(30, seconds * 0.2)]
    growth = (max(post_warmup) - min(post_warmup)) if post_warmup else None
    return {
        "seconds": result["seconds"],
        "mon": len(sequences),
        "hbt": result["hbt"],
        "malformed": result["malformed"],
        "partial_chunks": result["partial_chunks"],
        "gaps": gaps,
        "rss_min": min(post_warmup) if post_warmup else None,
        "rss_max": max(post_warmup) if post_warmup else None,
        "rss_growth": growth,
        "rss_samples": len(post_warmup),
    }


def run_qt_test() -> tuple[bool, str, dict]:
    if not QT_TEST.exists():
        return False, "Qt test executable not found", {}

    env = os.environ.copy()
    if QT_BIN.exists():
        env["PATH"] = str(QT_BIN) + os.pathsep + env.get("PATH", "")
    log_path = ROOT / "logs" / "stage4-qt-test.txt"
    completed = run_command(
        [str(QT_TEST), "-o", f"{log_path},txt"],
        cwd=QT_TEST.parent,
        timeout=60,
        env=env,
    )
    text = log_path.read_text(encoding="utf-8", errors="replace") if log_path.exists() else ""
    metrics = {}
    match = re.search(r"reconnect_ms=\s*(\d+)", text)
    if match:
        metrics["reconnect_ms"] = int(match.group(1))
    match = re.search(r"heartbeat_recovery_ms=\s*(\d+)", text)
    if match:
        metrics["heartbeat_recovery_ms"] = int(match.group(1))
    match = re.search(r"drop_frames=\s*(\d+)", text)
    if match:
        metrics["drop_frames"] = int(match.group(1))
    match = re.search(r"drop_rate=\s*([\d.]+)%", text)
    if match:
        metrics["drop_rate"] = float(match.group(1))
    return completed.returncode == 0 and "0 failed" in text, text, metrics


def add_section(lines: list[str], title: str, content: str) -> None:
    lines.extend(["", f"## {title}", "", "```text", content.strip(), "```"])


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--soak-seconds", type=int, default=180,
                        help="fragment/memory soak duration (default: 180)")
    parser.add_argument("--skip-qt", action="store_true")
    args = parser.parse_args()

    if not SERVER.exists():
        print(f"missing server executable: {SERVER}", file=sys.stderr)
        return 2

    print("[1/5] stage-1 protocol regression")
    stage1 = run_command([sys.executable, "tools/verify_stage1.py"], ROOT, timeout=90)
    print("[2/5] stage-2 server regression")
    stage2 = run_command([sys.executable, "tools/verify_stage2.py"], ROOT, timeout=90)

    qt_ok = False
    qt_text = "skipped"
    qt_metrics = {}
    if not args.skip_qt:
        print("[3/5] Qt reconnect / heartbeat test")
        qt_ok, qt_text, qt_metrics = run_qt_test()
    else:
        qt_ok = False

    print("[4/5] --drop 50 detection")
    drop50 = analyze_drop50()
    print("[5/5] fragment + memory soak")
    soak = analyze_soak(args.soak_seconds)

    stage1_ok = stage1.returncode == 0
    stage2_ok = stage2.returncode == 0
    drop_ok = drop50["expected"] and drop50["malformed"] == 0
    fragment_ok = soak["malformed"] == 0 and soak["gaps"] == 0 and soak["partial_chunks"] > 0
    memory_ok = (
        soak["rss_growth"] is not None
        and soak["rss_samples"] >= 3
        and soak["rss_growth"] <= 5.0
    )
    all_short_ok = (
        stage1_ok and stage2_ok and qt_ok
        and drop_ok and fragment_ok and memory_ok
    )

    snapshot = {
        "generated": dt.datetime.now().isoformat(timespec="seconds"),
        "stage1_ok": stage1_ok,
        "stage2_ok": stage2_ok,
        "qt_ok": qt_ok,
        "drop50": drop50,
        "soak": soak,
        "qt_metrics": qt_metrics,
        "stage1_output": stage1.stdout,
        "stage2_output": stage2.stdout,
        "qt_output": qt_text,
    }
    (ROOT / "logs" / "acceptance-data.json").write_text(
        json.dumps(snapshot, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )

    fps_match = re.search(r"stable-rate/fps: ([\d.]+) fps", stage1.stdout)
    fps = fps_match.group(1) if fps_match else "n/a"
    reconnect = qt_metrics.get("reconnect_ms")
    heartbeat = qt_metrics.get("heartbeat_recovery_ms")

    fragment_scaled = soak["seconds"] < TARGET_FRAGMENT_SECONDS
    memory_scaled = soak["seconds"] < TARGET_MEMORY_SECONDS

    def verdict(ok: bool, scaled: bool = False) -> str:
        if not ok:
            return "FAIL"
        return "PASS（缩短验证）" if scaled else "PASS"

    rss_text = (
        f"{soak['rss_min']:.1f}–{soak['rss_max']:.1f} MB，"
        f"波动 {soak['rss_growth']:.1f} MB"
        if soak["rss_growth"] is not None else "无有效 RSS 样本"
    )
    full_count = 6 + (0 if fragment_scaled else 1) + (0 if memory_scaled else 1)
    if all_short_ok and full_count == 8:
        summary = "八项验收完整通过。"
    elif all_short_ok:
        scaled_items = []
        if fragment_scaled:
            scaled_items.append("第 3 项")
        if memory_scaled:
            scaled_items.append("第 8 项")
        summary = (
            f"{full_count} 项完整通过，"
            f"{'、'.join(scaled_items)}为缩短验证。"
        )
    else:
        summary = "存在未通过项，不能进入发布候选。"

    generated = dt.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    lines = [
        "# 阶段 4 最终验收报告",
        "",
        f"- 生成时间：{generated}",
        f"- 分支：`dev-v2`",
        f"- 环境：Windows 10/11，MinGW GCC 8.1.0，Qt 5.12.9",
        f"- 采集时长：{soak['seconds']:.1f} 秒",
        f"- 原始长稳目标：半帧 {TARGET_FRAGMENT_SECONDS} 秒，内存 {TARGET_MEMORY_SECONDS} 秒",
        f"- 验收结论：{summary}",
        "",
        "## 八项验收",
        "",
        "| # | 检查项 | 实测 | 结论 |",
        "|---|---|---|---|",
        f"| 1 | 节拍精度 | {fps} fps | {verdict(stage1_ok)} |",
        f"| 2 | `--drop 50` 丢帧检测 | {len(drop50['gaps'])} 次跳号，共 {drop50['frames']} 帧 | {verdict(drop_ok)} |",
        f"| 3 | `--fragment` 半帧处理 | {soak['mon']} 帧重组，{soak['partial_chunks']} 次半帧读取，{soak['gaps']} 次序号断裂 | {verdict(fragment_ok, fragment_scaled)} |",
        f"| 4 | 命令粘包 | 阶段 2 自动测试 | {verdict(stage2_ok)} |",
        f"| 5 | 断线恢复 | {reconnect if reconnect is not None else 'n/a'} ms | {verdict(qt_ok)} |",
        f"| 6 | 心跳超时 | {heartbeat if heartbeat is not None else 'n/a'} ms | {verdict(qt_ok)} |",
        f"| 7 | 数据源切换 | SIM/AUTO/HW 检查 | {verdict(stage2_ok)} |",
        f"| 8 | 内存稳定 | 私有内存 {rss_text} | {verdict(memory_ok, memory_scaled)} |",
        "",
    ]

    if fragment_scaled or memory_scaled:
        scaled_text = []
        if fragment_scaled:
            scaled_text.append(f"第 3 项需跑满 {TARGET_FRAGMENT_SECONDS} 秒")
        if memory_scaled:
            scaled_text.append(f"第 8 项需跑满 {TARGET_MEMORY_SECONDS} 秒")
        lines.extend([
            "> 说明：" + "；".join(scaled_text) +
            "。本轮为缩短时长验证，不将对应项目标记为完整通过。",
            "",
        ])

    add_section(lines, "阶段 1 原始输出", stage1.stdout)
    add_section(lines, "阶段 2 原始输出", stage2.stdout)
    add_section(lines, "Qt 集成测试输出", qt_text)
    add_section(lines, "drop 50 检查数据", str(drop50))
    add_section(lines, "Soak 检查数据", str(soak))

    report = ROOT / "logs" / "acceptance-report.md"
    report.write_text("\n".join(lines) + "\n", encoding="utf-8")

    print(f"acceptance report: {report}")
    print(f"stage1={stage1_ok} stage2={stage2_ok} qt={qt_ok} "
          f"drop50={drop_ok} fragment={fragment_ok} memory={memory_ok}")

    return 0 if all_short_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
