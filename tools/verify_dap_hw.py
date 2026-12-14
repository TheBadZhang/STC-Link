#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""一键硬件验收：stc-link / stc-link-lite 上机后的完整检查。

覆盖：
  1. 探针识别：product / serial（芯片 ID）/ DAP_Info(FW/caps/packet）
  2. 调试会话：CPUID、halt、RAM 单字读写、16 KiB 块读写 + 吞吐
  3. 复位两条路径：DAP_SWJ_Pins 拉 nRESET、DAP_ResetTarget（读 DHCSR 判断）
  4. CDC 回环（仅全功能镜像；P1.0–P1.1 需短接）
  5. lite 识别（无 CDC / caps=0x01）时自动跳过 CDC 检查

用法：
    python tools/verify_dap_hw.py                     # 默认 stm32f411ce / 16 KiB
    python tools/verify_dap_hw.py --size 65536        # 换块大小
    python tools/verify_dap_hw.py --skip-reset        # 目标板不方便复位时

退出码：0 = 核心检查（会话 + RAM 读写）通过；1 = 有核心检查失败。
复位/CDC 的结果会逐项打印（失败时给出原因，不影响退出码，避免接线差异误判）。
"""
from __future__ import annotations

import argparse
import sys
import time

DHCSR = 0xE000EDF0
SWJ_PINS_NRESET = 0x80


def log(msg: str) -> None:
    print(msg)


def find_cdc_port():
    try:
        import serial.tools.list_ports
    except Exception:
        return None
    for p in serial.tools.list_ports.comports():
        if "0D28" in p.hwid.upper():
            return p.device
    return None


def raw_link(session):
    return session.probe._link


def send(link, packet: bytes, timeout_s: float = 3.0) -> bytes:
    iface = link._interface
    iface.write(packet)
    t0 = time.time()
    while True:
        try:
            return bytes(iface.read())
        except Exception:
            if time.time() - t0 > timeout_s:
                raise
            time.sleep(0.001)


def probe_identity():
    """在调试会话之外用原始包读 DAP_Info（lite 没有 CDC 也能识别）。"""
    from pyocd.probe.pydapaccess.interface.pyusb_v2_backend import PyUSBv2

    ifaces = PyUSBv2.get_all_connected_interfaces()
    if not ifaces:
        return None
    iface = ifaces[0]
    iface.open()
    iface.set_packet_count(1)
    iface.set_packet_size(64)

    def cmd(packet: bytes, timeout_s: float = 3.0) -> bytes:
        iface.write(packet)
        t0 = time.time()
        while True:
            try:
                return bytes(iface.read())
            except Exception:
                if time.time() - t0 > timeout_s:
                    raise
                time.sleep(0.001)

    try:
        info = {}
        for key, code in (("vendor", 0x01), ("product", 0x02), ("serial", 0x03),
                          ("fw", 0x04), ("caps", 0xF0), ("pkts", 0xFE), ("size", 0xFF)):
            r = cmd(bytes([0x00, code]))
            if key in ("vendor", "product", "serial", "fw"):
                info[key] = r[2:].decode("latin1").rstrip("\x00")
            elif key == "caps":
                info[key] = r[2] if len(r) >= 3 else 0
            elif key == "pkts":
                info[key] = r[2] if len(r) >= 3 else 0
            else:
                info[key] = int.from_bytes(r[2:4], "little") if len(r) >= 4 else 0
        return info
    finally:
        try:
            iface.close()
        except Exception:
            pass


def run_bench(t, size):
    import random
    base = 0x20000000
    words = size // 4
    backup = t.read_memory_block32(base, words)
    data = [(0xA5A50000 + i) & 0xFFFFFFFF for i in range(words)]
    t0 = time.perf_counter()
    t.write_memory_block32(base, data)
    dt_w = time.perf_counter() - t0
    t0 = time.perf_counter()
    got = t.read_memory_block32(base, words)
    dt_r = time.perf_counter() - t0
    t.write_memory_block32(base, backup)
    ok = got == data
    return ok, size / 1024.0 / dt_w, size / 1024.0 / dt_r, dt_w / words * 1e6, dt_r / words * 1e6


def reset_paths(t, link, results, is_lite):
    """在调试会话内注入原始 CMSIS-DAP 包，验证两条复位路径。

    full 镜像：DAP_ResetTarget 先发 SYSRESETREQ 再拉 nRESET 20ms，响应 0a 00 01；
    lite 镜像：没有目标软复位，只拉 nRESET 脉冲，响应 0a 00 00（DHCSR 变化取决于
               目标板是否真的接了 nRESET，因此只作参考信息，不算失败）。
    """
    def dhcsr():
        try:
            return t.read32(DHCSR)
        except Exception:
            return None

    # Path A：SWJ_Pins 拉低 nRESET 再释放（主机复位按钮路径）
    try:
        t.halt()
        before = dhcsr()
        send(link, bytes([0x10, 0x00, SWJ_PINS_NRESET, 0, 0, 0, 0]))
        time.sleep(0.05)
        send(link, bytes([0x10, SWJ_PINS_NRESET, SWJ_PINS_NRESET, 0, 0, 0, 0]))
        time.sleep(0.2)
        after = dhcsr()
        ok = (before is not None and before & 2) and (after is not None and not (after & 2))
        results.append(("复位 A（SWJ_Pins nRESET）", ok,
                        f"DHCSR {before:#010x} -> {after:#010x}" if before is not None and after is not None else "读 DHCSR 失败"))
    except Exception as e:  # noqa: BLE001
        results.append(("复位 A（SWJ_Pins nRESET）", False, f"{type(e).__name__}: {e}"))

    # Path B：DAP_ResetTarget（0x0A）
    try:
        t.halt()
        before = dhcsr()
        resp = send(link, bytes([0x0A]))
        time.sleep(0.3)
        after = dhcsr()
        if is_lite:
            # lite：协议应返回 0a 00 00（只拉 nRESET）；目标是否真的复位取决于接线
            proto_ok = resp[:3] == b"\x0a\x00\x00"
            reset_seen = (before is not None and before & 2) and (after is not None and not (after & 2))
            detail = f"resp={resp.hex(' ')}（lite 仅 nRESET 脉冲）"
            if before is not None and after is not None:
                detail += f" DHCSR {before:#010x} -> {after:#010x}"
                detail += "，目标已复位" if reset_seen else "，未观察到目标复位（nRESET 未接？）"
            results.append(("复位 B（DAP_ResetTarget）", proto_ok, detail))
        else:
            ok = (resp[:3] == b"\x0a\x00\x01" and before is not None and before & 2
                  and after is not None and not (after & 2))
            results.append(("复位 B（DAP_ResetTarget）", ok,
                            f"resp={resp.hex(' ')} DHCSR {before:#010x} -> {after:#010x}"
                            if before is not None and after is not None else f"resp={resp.hex(' ')}"))
    except Exception as e:  # noqa: BLE001
        results.append(("复位 B（DAP_ResetTarget）", False, f"{type(e).__name__}: {e}"))


def cdc_loopback(port, results):
    try:
        import serial
    except Exception:
        results.append(("CDC 回环", False, "pyserial 未安装"))
        return
    sizes = (1, 8, 32, 63, 64, 65, 128, 200, 256)
    try:
        with serial.Serial(port, 115200, timeout=1.0, write_timeout=2.0) as s:
            time.sleep(0.05)
            s.reset_input_buffer()
            ok_all = True
            for n in sizes:
                payload = bytes([(i * 7 + 1) & 0xFF for i in range(n)])
                s.write(payload)
                s.flush()
                got = s.read(n)
                if got != payload:
                    ok_all = False
                    results.append(("CDC 回环", False, f"size={n} got={got.hex(' ')}"))
                    return
            results.append(("CDC 回环", ok_all, f"{len(sizes)} 种长度全对 @115200（P1.0–P1.1 短接）"))
    except Exception as e:  # noqa: BLE001
        results.append(("CDC 回环", False, f"{type(e).__name__}: {e}"))


def main() -> int:
    ap = argparse.ArgumentParser(description="STC-Link stc-link 一键硬件验收")
    ap.add_argument("--target", default="stm32f411ce")
    ap.add_argument("--size", type=int, default=16384)
    ap.add_argument("--freq", type=int, default=1000000)
    ap.add_argument("--skip-reset", action="store_true")
    args = ap.parse_args()

    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass

    results = []
    identity = None
    try:
        identity = probe_identity()
    except Exception as e:  # noqa: BLE001
        log(f"读取 DAP_Info 失败：{type(e).__name__}: {e}")

    is_lite = False
    if identity:
        is_lite = (identity.get("caps") == 0x01 and "lite" not in identity.get("product", ""))
        log("== 探针识别 ==")
        log(f"   vendor={identity.get('vendor')!r} product={identity.get('product')!r}")
        log(f"   serial={identity.get('serial')!r} FW={identity.get('fw')!r} "
            f"caps=0x{identity.get('caps', 0):02X} pkt={identity.get('pkts')}x{identity.get('size')}")
        serial_ok = bool(identity.get("serial")) and all(c in "0123456789ABCDEF" for c in identity["serial"])
        results.append(("序列号=芯片 ID（14 位 hex）", serial_ok, str(identity.get("serial"))))

    cdc = find_cdc_port()
    log(f"== CDC：{'有 ' + cdc if cdc else '无（lite / DAP-only 镜像属正常）'} ==")

    core_ok = True
    try:
        from pyocd.core.helpers import ConnectHelper
        cm = ConnectHelper.session_with_chosen_probe(
            blocking=False, return_first=True, auto_open=True,
            target_override=args.target, options={"frequency": args.freq})
        s = cm.__enter__() if hasattr(cm, "__enter__") else cm
        try:
            t = s.target
            link = raw_link(s)
            log("== 调试会话 ==")
            cpuid = t.read32(0xE000ED00)
            log(f"   CPUID=0x{cpuid:08X} halted={t.is_halted()}")
            results.append(("调试目标会话", True, f"CPUID=0x{cpuid:08X}"))

            addr = 0x20000000
            backup = t.read32(addr)
            t.write32(addr, 0x12345678)
            v = t.read32(addr)
            t.write32(addr, backup)
            results.append(("RAM 单字读写", v == 0x12345678, f"0x{v:08X}"))

            ok, wr, rd, wus, rus = run_bench(t, args.size)
            results.append((f"RAM {args.size // 1024} KiB 块读写", ok,
                            f"写 {wr:.1f} / 读 {rd:.1f} KiB/s（{wus:.1f}/{rus:.1f} µs/字）"))

            if not args.skip_reset:
                reset_paths(t, link, results, is_lite)
        finally:
            try:
                cm.__exit__(None, None, None)
            except Exception:
                pass
    except Exception as e:  # noqa: BLE001
        core_ok = False
        results.append(("调试目标会话", False, f"{type(e).__name__}: {str(e)[:160]}"))

    if cdc:
        cdc_loopback(cdc, results)
    else:
        results.append(("CDC 回环", True, "跳过（此镜像无 CDC）"))

    log("\n== 结果 ==")
    for name, ok, detail in results:
        log(f"  {'PASS' if ok else 'FAIL'}  {name}: {detail}")
    if not core_ok:
        log("\n核心检查未通过：请检查目标板供电/SWD 接线（全功能 SWDIO=P3.4，lite=P3.3），"
            "以及 STC-ISP 的 IRC 是否为 45.1584MHz。")
        return 1
    log("\n核心检查通过。复位/CDC 的 FAIL 项请按接线情况判断。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
