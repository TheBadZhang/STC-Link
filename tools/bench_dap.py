#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""测量 STC-Link 探针（CMSIS-DAP v2 bulk）的实际 SWD 吞吐。

方法（与根目录 README.md 的验证口径一致）：
  1. 连上探针 + 目标，halt；
  2. **先把要测的 RAM 区域备份**（安全第一）；
  3. 读测试：整块读 → 计时 → KiB/s；
  4. 写测试：整块写 → 计时 → 读回最后一个字强制冲刷 → KiB/s；
  5. 测完把备份写回并复位运行。

用法：
    python tools/bench_dap.py                          # 默认 F411 / 0x20000000 / 16 KiB / 1M,2M,3M
    python tools/bench_dap.py --size 65536 --freqs 1M,2M,3M
    python tools/bench_dap.py --target stm32f411ce --addr 0x20000000 --keep     # 不恢复
依赖：pyOCD。只碰 RAM，不动 Flash。
"""

from __future__ import annotations

import argparse
import sys
import time


def parse_freq(text: str) -> int:
    t = text.strip().lower()
    mult = 1
    if t.endswith("k"):
        mult, t = 1000, t[:-1]
    elif t.endswith("m"):
        mult, t = 1000000, t[:-1]
    return int(float(t) * mult)


def open_session(target: str, freq: int):
    """打开一个 pyOCD 会话（兼容 0.45+ 的 API 变化）。"""
    from pyocd.core.helpers import ConnectHelper
    # 0.45: session_with_chosen_probe(blocking, return_first, unique_id, auto_open, options, **kwargs)
    if hasattr(ConnectHelper, "session_with_chosen_probe"):
        return ConnectHelper.session_with_chosen_probe(
            blocking=False, return_first=True, auto_open=True,
            options={"frequency": freq}, target_override=target)
    # 老版本
    return ConnectHelper.session_with_channel_open(  # type: ignore[attr-defined]
        target_override=target, options={"frequency": freq})


def main() -> int:
    # Windows 控制台默认 GBK；先切 UTF-8，--help 里的 µ 才不会编码失败
    try:
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    except Exception:  # noqa: BLE001
        pass

    ap = argparse.ArgumentParser()
    ap.add_argument("--target", default="stm32f411ce")
    ap.add_argument("--addr", default="0x20000000")
    ap.add_argument("--size", type=int, default=16384, help="测试块大小（字节，4 的倍数）")
    ap.add_argument("--freqs", default="1M,2M,3M", help="逗号分隔，如 1M,2M,3M")
    ap.add_argument("--keep", action="store_true", help="测完不把原内容写回")
    ap.add_argument("--latency", action="store_true",
                    help="额外测单次 read32 / write32 的往返延迟（µs）")
    args = ap.parse_args()

    addr = int(args.addr, 0)
    size = args.size - (args.size % 4)
    nwords = size // 4
    freqs = [parse_freq(x) for x in args.freqs.split(",") if x.strip()]

    print(f"目标 {args.target} / 地址 0x{addr:08X} / 块大小 {size} B / 频率 {args.freqs}")
    print(f"{'SWCLK':>8} | {'写 KiB/s':>9} | {'读 KiB/s':>9} | {'写 µs/字':>9} | {'读 µs/字':>9}")
    print("-" * 68)

    for freq in freqs:
        cm = None
        session = None
        for attempt in (1, 2, 3):
            try:
                cm = open_session(args.target, freq)
                if cm is None:
                    raise RuntimeError("没有可用探针/目标")
                session = cm.__enter__() if hasattr(cm, "__enter__") else cm
                if session is None or session.target is None:
                    raise RuntimeError("会话未打开")
                break
            except Exception as exc:  # noqa: BLE001
                session = None
                if attempt == 3:
                    print(f"{freq/1000:7.0f}k | 连接失败：{exc.__class__.__name__}: {exc}")
                else:
                    time.sleep(0.6)   # 等探针从上一轮恢复
        if session is None:
            continue

        try:
            target = session.target
            target.reset_and_halt()

            # 备份
            backup = target.read_memory_block32(addr, nwords)

            # ---- 写测试 ----
            data = [(0xA5A50000 | i) & 0xFFFFFFFF for i in range(nwords)]
            t0 = time.perf_counter()
            target.write_memory_block32(addr, data)
            target.read32(addr + size - 4)  # 冲刷，避免把开销记到下一次
            t1 = time.perf_counter()
            write_s = t1 - t0

            # ---- 读测试 ----
            t0 = time.perf_counter()
            got = target.read_memory_block32(addr, nwords)
            t1 = time.perf_counter()
            read_s = t1 - t0

            # 校验（防止"看起来快其实是没发出去"）
            ok = all(got[i] == data[i] for i in range(0, nwords, 97))
            if not ok:
                print(f"{freq/1000:7.0f}k | 数据校验失败（读回与写入不一致）")
                continue

            kib = size / 1024.0
            print(f"{freq/1000:7.0f}k | {kib/write_s:9.1f} | {kib/read_s:9.1f} | "
                  f"{write_s/nwords*1e6:9.1f} | {read_s/nwords*1e6:9.1f}")

            if args.latency:
                # 单次 32 位读写往返（含 USB 往返 + DAP 命令开销）
                nrep = 40
                t0 = time.perf_counter()
                for _ in range(nrep):
                    target.read32(addr)
                t1 = time.perf_counter()
                r_lat = (t1 - t0) / nrep * 1e6
                t0 = time.perf_counter()
                for i in range(nrep):
                    target.write32(addr, 0xA5A50000 | i)
                t1 = time.perf_counter()
                w_lat = (t1 - t0) / nrep * 1e6
                print(f"{'':8} |            |            | "
                      f"{w_lat:9.0f}* | {r_lat:9.0f}*   (单次往返 µs)")

            # 恢复 + 复位运行
            if not args.keep:
                target.write_memory_block32(addr, backup)
                target.read32(addr + size - 4)
            target.reset()
        except Exception as exc:  # noqa: BLE001
            print(f"{freq/1000:7.0f}k | 测试失败：{exc.__class__.__name__}: {exc}")
        finally:
            try:
                if hasattr(cm, "__exit__"):
                    cm.__exit__(None, None, None)
                else:
                    session.close()
            except Exception:  # noqa: BLE001
                pass

    print()
    print("说明：只测 RAM（不改 Flash）；每轮已备份并在测后恢复（--keep 可跳过恢复）。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
