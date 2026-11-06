#!/usr/bin/env python3
"""Stage-1 protocol acceptance checks for mini_sim_server.

Requires only the Python standard library. Run from the repository root:

    python tools/verify_stage1.py
"""

from __future__ import annotations

import pathlib
import socket
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
SERVER = ROOT / "mini_sim_server.exe"
HOST = "127.0.0.1"
PORT = 9000


def wait_for_server(process: subprocess.Popen, timeout_s: float = 3.0) -> None:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"server exited early with {process.returncode}")
        try:
            sock = socket.create_connection((HOST, PORT), timeout=0.2)
            sock.close()
            return
        except OSError:
            time.sleep(0.05)
    raise RuntimeError("server did not listen on port 9000")


def capture(args: list[str], duration_s: float) -> dict:
    process = subprocess.Popen(
        [str(SERVER), *args],
        cwd=str(ROOT),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        wait_for_server(process)
        sock = socket.create_connection((HOST, PORT), timeout=2.0)
        sock.settimeout(0.2)
        buf = bytearray()
        mon: list[tuple[float, list[str]]] = []
        hbt: list[tuple[float, list[str]]] = []
        partial_chunks = 0
        t0 = time.monotonic()

        while time.monotonic() - t0 < duration_s:
            try:
                chunk = sock.recv(65536)
            except socket.timeout:
                continue
            if not chunk:
                break
            now = time.monotonic()
            buf.extend(chunk)

            # Detect a chunk that ends inside a frame. With --fragment, the
            # final '$' after the final '#' is the beginning of a split frame.
            if chunk.rfind(b"$") > chunk.rfind(b"#"):
                partial_chunks += 1

            while True:
                start = buf.find(b"$")
                if start < 0:
                    buf.clear()
                    break
                end = buf.find(b"#", start)
                if end < 0:
                    del buf[:start]
                    break
                frame = bytes(buf[start : end + 1])
                del buf[: end + 1]
                fields = frame.decode("ascii", errors="replace").split(",")
                if fields[0] == "$MON":
                    mon.append((now, fields))
                elif fields[0] == "$HBT":
                    hbt.append((now, fields))

        sock.close()
        return {
            "mon": mon,
            "hbt": hbt,
            "partial_chunks": partial_chunks,
            "elapsed": time.monotonic() - t0,
        }
    finally:
        process.terminate()
        try:
            process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=2)
        time.sleep(0.15)


def seqs(result: dict) -> list[int]:
    return [int(fields[1]) for _, fields in result["mon"]]


def check(name: str, condition: bool, detail: str) -> None:
    if not condition:
        raise AssertionError(f"{name}: {detail}")
    print(f"PASS  {name}: {detail}")


def test_stable_rate() -> None:
    result = capture(["--rate", "200"], 6.2)
    values = seqs(result)
    check("stable-rate/frames", len(values) >= 27, f"{len(values)} MON frames in 6.2 s")
    gaps = [b - a for a, b in zip(values, values[1:])]
    check("stable-rate/sequence", all(g == 1 for g in gaps), "all sequence gaps are 1")
    span = result["mon"][-1][0] - result["mon"][0][0]
    rate = (values[-1] - values[0]) / span
    check("stable-rate/fps", abs(rate - 5.0) < 0.05, f"{rate:.4f} fps")
    check("stable-rate/heartbeat", len(result["hbt"]) >= 2, f"{len(result['hbt'])} HBT frames")


def test_rate_override() -> None:
    result = capture(["--rate", "50"], 3.2)
    values = seqs(result)
    expected = 3.2 / 0.05
    check(
        "rate-override/count",
        abs(len(values) - expected) <= 3,
        f"{len(values)} frames, expected about {expected:.0f}",
    )
    gaps = [b - a for a, b in zip(values, values[1:])]
    check("rate-override/sequence", all(g == 1 for g in gaps), "sequence remains contiguous")


def test_drop() -> None:
    # 5 fps 下至少需要跨过 seq=10、20、30，短窗口容易只看到一次跳号。
    result = capture(["--drop", "10"], 6.2)
    values = seqs(result)
    gaps = [b - a for a, b in zip(values, values[1:])]
    dropped = sum(1 for gap in gaps if gap == 2)
    check("drop/gaps", dropped >= 2, f"detected {dropped} seq gaps")
    check("drop/pattern", all(gap in (1, 2) for gap in gaps), "only expected gaps are 1 or 2")


def test_fragment() -> None:
    result = capture(["--fragment"], 5.2)
    values = seqs(result)
    check("fragment/frames", len(values) >= 23, f"{len(values)} MON frames reconstructed")
    gaps = [b - a for a, b in zip(values, values[1:])]
    check("fragment/sequence", all(g == 1 for g in gaps), "all frames complete and ordered")
    check(
        "fragment/partial-reads",
        result["partial_chunks"] > 0,
        f"{result['partial_chunks']} receive events ended inside a frame",
    )


def main() -> int:
    if not SERVER.exists():
        print(f"missing server executable: {SERVER}", file=sys.stderr)
        return 2
    try:
        test_stable_rate()
        test_rate_override()
        test_drop()
        test_fragment()
    except Exception as exc:
        print(f"FAIL  {exc}", file=sys.stderr)
        return 1
    print("ALL STAGE-1 CHECKS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
