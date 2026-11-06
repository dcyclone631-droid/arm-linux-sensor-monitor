#!/usr/bin/env python3
"""Stage-2 acceptance checks for the threaded mini_sim_server.

Covers SIM/HW source selection, TCP command sticky/split packets,
STOP handling, and graceful process shutdown.

    python tools/verify_stage2.py
"""

from __future__ import annotations

import os
import pathlib
import signal
import socket
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
SERVER = ROOT / "mini_sim_server.exe"
HOST = "127.0.0.1"
PORT = 9000


def wait_for_port(timeout_s: float = 3.0) -> None:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        try:
            sock = socket.create_connection((HOST, PORT), timeout=0.2)
            sock.close()
            time.sleep(0.15)
            return
        except OSError:
            time.sleep(0.05)
    raise RuntimeError("server did not listen on port 9000")


def start_server(args: list[str]) -> subprocess.Popen:
    flags = 0
    if os.name == "nt":
        flags = subprocess.CREATE_NEW_PROCESS_GROUP
    process = subprocess.Popen(
        [str(SERVER), *args],
        cwd=str(ROOT),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        creationflags=flags,
    )
    wait_for_port()
    return process


def stop_server(process: subprocess.Popen) -> None:
    if process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=1.5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=1.5)


def read_frames(sock: socket.socket, duration_s: float) -> list[bytes]:
    frames: list[bytes] = []
    buf = bytearray()
    deadline = time.monotonic() + duration_s
    sock.settimeout(0.15)
    while time.monotonic() < deadline:
        try:
            chunk = sock.recv(65536)
        except socket.timeout:
            continue
        if not chunk:
            break
        buf.extend(chunk)
        while True:
            start = buf.find(b"$")
            if start < 0:
                buf.clear()
                break
            end = buf.find(b"#", start)
            if end < 0:
                del buf[:start]
                break
            frames.append(bytes(buf[start : end + 1]))
            del buf[: end + 1]
    return frames


def check(name: str, condition: bool, detail: str) -> None:
    if not condition:
        raise AssertionError(f"{name}: {detail}")
    print(f"PASS  {name}: {detail}")


def test_source(mode: str) -> None:
    process = start_server(["--source", mode, "--rate", "200"])
    try:
        sock = socket.create_connection((HOST, PORT), timeout=2.0)
        frames = read_frames(sock, 2.2)
        sock.close()
        mon = [f for f in frames if f.startswith(b"$MON")]
        dev = [f for f in frames if f.startswith(b"$DEV")]
        check(f"source-{mode}/frames", len(mon) >= 9, f"{len(mon)} MON frames")
        check(f"source-{mode}/device", bool(dev) and b"Mini2440-SIM" in dev[0],
              f"device={dev[0].decode() if dev else 'none'}")
    finally:
        stop_server(process)


def test_source_hw_fails_without_devices() -> None:
    process = subprocess.Popen(
        [str(SERVER), "--source", "hw"],
        cwd=str(ROOT),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        rc = process.wait(timeout=2.0)
    except subprocess.TimeoutExpired:
        stop_server(process)
        raise AssertionError("hw source did not fail fast without /dev nodes")
    check("source-hw/fail-fast", rc != 0, f"exit code {rc}")


def test_sticky_commands() -> None:
    process = start_server(["--source", "sim", "--rate", "200"])
    try:
        sock = socket.create_connection((HOST, PORT), timeout=2.0)
        sock.sendall(b"$CMD,GET_DEV#$CMD,START#")
        frames = read_frames(sock, 1.2)
        sock.close()
        ack_dev = any(f.startswith(b"$ACK,GET_DEV") for f in frames)
        ack_start = any(f.startswith(b"$ACK,START") for f in frames)
        check("commands-sticky/get_dev", ack_dev, "GET_DEV ACK received")
        check("commands-sticky/start", ack_start, "START ACK received")
    finally:
        stop_server(process)


def test_split_command() -> None:
    process = start_server(["--source", "sim", "--rate", "200"])
    try:
        sock = socket.create_connection((HOST, PORT), timeout=2.0)
        sock.sendall(b"$CMD,GE")
        time.sleep(0.1)
        sock.sendall(b"T_DEV#")
        frames = read_frames(sock, 1.2)
        sock.close()
        ack_dev = any(f.startswith(b"$ACK,GET_DEV") for f in frames)
        check("commands-split/get_dev", ack_dev, "split command reassembled")
    finally:
        stop_server(process)


def test_stop_command() -> None:
    process = start_server(["--source", "sim", "--rate", "200"])
    try:
        sock = socket.create_connection((HOST, PORT), timeout=2.0)
        sock.sendall(b"$CMD,GET_DEV#$CMD,STOP#")
        frames = read_frames(sock, 1.0)
        sock.close()
        ack_stop = any(f.startswith(b"$ACK,STOP") for f in frames)
        check("stop/ack", ack_stop, "STOP ACK received")
    finally:
        stop_server(process)


def test_graceful_signal() -> None:
    flags = subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0
    process = subprocess.Popen(
        [str(SERVER), "--source", "sim", "--rate", "1000"],
        cwd=str(ROOT),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        creationflags=flags,
    )
    time.sleep(0.5)
    try:
        if os.name == "nt":
            process.send_signal(signal.CTRL_BREAK_EVENT)
        else:
            process.send_signal(signal.SIGTERM)
        rc = process.wait(timeout=2.5)
    except subprocess.TimeoutExpired:
        stop_server(process)
        raise AssertionError("server did not exit after termination signal")
    check("shutdown/graceful", rc == 0, f"exit code {rc}")


def main() -> int:
    if not SERVER.exists():
        print(f"missing server executable: {SERVER}", file=sys.stderr)
        return 2
    try:
        test_source("sim")
        test_source("auto")
        test_source_hw_fails_without_devices()
        test_sticky_commands()
        test_split_command()
        test_stop_command()
        test_graceful_signal()
    except Exception as exc:
        print(f"FAIL  {exc}", file=sys.stderr)
        return 1
    print("ALL STAGE-2 CHECKS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
