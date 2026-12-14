# STC-Link

STC8H8K64U 上的 **CMSIS-DAP v2（bulk）调试器固件**工程，使用 **Makefile + SDCC 4.6(mcs51) + C11**
构建。仓库只编译 `src/` 下的自包含 DAP 工程（扁平布局，**24 个文件全部在根目录**，
无子目录），产出 **2 个镜像**：

| 目标 | 产物 | Flash | XRAM | IRAM 栈余量 | 说明 |
| --- | --- | --- | --- | --- | --- |
| `stc-link` | `build/stc-link.hex`（74,799 B） | **31,016 B（47.3%）** | 1,079 B | 223 B | DAP v2 bulk + CDC ACM 复合（3 接口/5 端点，WinUSB + usbser，MS OS 2.0）；含 **3 MHz 汇编 SWD 快路径** |
| `stc-link-lite` | `build/stc-link-lite.hex`（29,436 B） | **12,204 B（18.6%）** | 400 B | 165 B | 仅 DAP v2 bulk（2 接口 + IAD），SWDIO=P3.3，12 KiB 预算（余量 84 B）；不编入快路径，字节与加 3M 快路径前完全一致 |

合计：Flash **43,220 B**，`.hex` 合计 **104,235 B**。

- `stc-link` SHA256：`F935FC7497A201A11ED93BC82891A6ACD7359D96177A8E097F88C7CB606DA50C`
- `stc-link-lite` SHA256：`07183F02DA5EA557A171D38946A0705052D3E0C14828DD9881BB3EDE529F1C83`

两个镜像都用 **fosc = IRC = 45.1584MHz**；STC-ISP 下载时 IRC 必须选 **45.1584MHz**
（`build.ps1 -Fosc` / Makefile `FOSC` 默认 45158400）。合并版全功能镜像已完成实板验证
（2026-12-14，v2）：**3 MHz 请求档 写 98.5 / 读 102.8 KiB/s**（同一台机器旧固件
2 MHz/3 MHz 档均为 59.9/58.5，3M 快路径 **+64% 写 / +76% 读**），详见
[docs/DAP.md](docs/DAP.md) §3.3、§7。

> `stc8h-template/` 只是**参考模板，不参与任何编译**；构建入口是根目录
> `build.ps1`（内部调用 `make`）。

---

## 快速开始

```powershell
# 推荐：build.ps1 自动定位 SDCC，设置 SDCC_BIN/PATH，再调用 make
pwsh -File build.ps1

# 清理后重建
pwsh -File build.ps1 -Clean

# 指定 SDCC 目录 / 主频 / 并行数
pwsh -File build.ps1 -SdccBin "C:/path/to/sdcc/bin" -Fosc 45158400 -Jobs 8
```

也可以直接调用 make（先设置 `SDCC_BIN`）：

```powershell
$env:SDCC_BIN = "C:/path/to/sdcc/bin"
make                  # 两个镜像
make stc-link         # 只构建完整镜像
make stc-link-lite    # 只构建精简镜像
make clean            # 删除 build/
```

`build.ps1` 参数：

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| `-SdccBin` | `$env:SDCC_BIN` / 自动探测 | SDCC 的 bin 目录（含 `sdcc(.exe)` 与 `cc1`） |
| `-Fosc` | `45158400` | 主频（Hz），写入 `MAIN_Fosc`；必须与 STC-ISP IRC 一致 |
| `-Jobs` | CPU 核数 | 传给 `make -j` |
| `-Clean` | 关 | 先 `make clean` 再构建 |
| `-Make` | `make` / `mingw32-make` | 显式指定 make 可执行文件 |

产物在仓库根 **`build/`**：

| 文件 | 说明 |
| --- | --- |
| `stc-link.hex` / `stc-link-lite.hex` | Intel HEX（STC-ISP 直接可下载） |
| `*.map` | 链接映射表（符号地址） |
| `*.mem` | 内存占用报告（IRAM 布局、栈余量、XRAM/Flash 占用） |
| `*.lk` | 链接器输入文件列表 |
| `obj/` | 各源文件的 `.rel` 中间产物 |

环境要求、SDCC 的 PATH 坑、验证命令见 [docs/BUILD.md](docs/BUILD.md)；
目录结构见 [docs/STRUCTURE.md](docs/STRUCTURE.md)。

---

## 目录结构

```text
STC-Link/
├─ build.ps1                    # 构建入口：定位 SDCC、设置 SDCC_BIN/PATH、调用 make
├─ Makefile                     # 根构建规则：FOSC、源文件列表、输出 build/
├─ src/                    # 自包含 DAP 工程（扁平布局，24 个文件全部在根目录）
│  ├─ main.c                    #   完整镜像：启动/主循环/看门狗/DAP 队列与轮询/LED
│  ├─ main_lite.c               #   lite 镜像：启动/单包主循环/IRQ suspend/STALL 桩
│  │                            #   （lite 的 DAP 命令层也已合并进此文件）
│  ├─ DAP.c/.h                  #   CherryDAP 命令层（仅完整镜像；含 block 传输优化）
│  ├─ DAP_config.h              #   命令层配置（引脚/NRESET/LED/包长/字符串）
│  ├─ cdc_bridge.c/.h           #   完整镜像的 CDC ACM ↔ UART2 桥
│  ├─ usb_desc.c/.h             #   设备/配置/BOS/MS OS 2.0 描述符 + 端点表
│  │                            #   （完整镜像的 usb_app_class_setup 也在 usb_desc.c 内）
│  ├─ usb_ident.h               #   USB 身份串（描述符与 DAP_Info 共用）
│  ├─ stc_usb_dev.c/.h          #   STC8H 专用 USB 设备栈
│  ├─ board.c/.h                #   板级引脚、LED、NRESET、DTR/RTS、芯片唯一 ID、延时
│  ├─ swd_phys.c/.h             #   SWD 位翻转慢路径 + 命令层适配/目标软复位
│  ├─ swd_fast.c/.h             #   3 MHz SWD 汇编快路径（仅完整镜像；15-clock/bit）
│  ├─ config.h                  #   主频等全局配置
│  ├─ stc8h.h                   #   SDCC 版 SFR/位定义
│  ├─ compiler.h / defs.h       #   编译器抽象 / 语义宏
│  ├─ sdcc_compat.h             #   CherryDAP 源码的 SDCC 兼容层
│  └─ README.md                 #   构建/烧录/引脚/主机使用/维护要点
├─ docs/                        # 构建、结构、DAP、USB 设备栈、移植规范与历史存档
├─ tools/                       # 构建统计、产物检查、硬件验收/诊断脚本
└─ stc8h-template/              # 参考模板（不参与编译；内部内容原样保留）
```

`src/` 是扁平的：没有 `chip/`、`port/`、`usbdev/`、`dap/` 子目录，构建 include
只有 `-Istc-link`。`usb_app_hooks.c` 已合并进 `usb_desc.c`，`dap_main.c` 已合并进 `main.c`，
`dap_min.c/.h` 已合并进 `main_lite.c`，`usb_compat.h` 已删除（统一 include
`usb_desc.h`）。

---

## 构建与烧录

- 工具链：SDCC 4.6（mcs51），`--model-large`；完整镜像带 `--stack-auto`，
  lite 用 `--opt-code-size`。
- 主频：Makefile 变量 `FOSC`（默认 `45158400`）写入 `MAIN_Fosc`；`build.ps1 -Fosc`
  或 `make FOSC=<Hz>` 覆盖。必须与 STC-ISP 的 IRC 完全一致。
- **STC-ISP**：芯片选 `STC8H8K64U`，IRC 选 **45.1584MHz**，勾选「复位脚用作 I/O 口」，
  下载 `build/stc-link.hex` 或 `build/stc-link-lite.hex` 后重新上电。
  STC8H8K64U 的 USB-ISP 需要**冷启动时 P3.2 拉低**（或用户程序写 `IAP_CONTR=0x60`）；
  本固件未实现 `@STCISP#`/不停电下载，所以重烧固件时要按住/短接 P3.2（=SWCLK）再上电，
  STC-ISP 出现 `(HID1) USB-Writer` 后下载；只重新插拔 USB 会回到用户固件。
- 完整镜像的 SWDIO = **P3.4**，lite 的 SWDIO = **P3.3**；NRESET = P5.4。
- Windows 免驱：DAP 走 WinUSB（MS OS 2.0），CDC 走 usbser.sys。

详细引脚、主机工具（pyOCD/OpenOCD/Keil）、复位和故障排查见
[src/README.md](src/README.md) 与 [docs/DAP.md](docs/DAP.md)。

---

## 验证结果

| 验证项 | 命令 | 结果 |
| --- | --- | --- |
| 全量构建 | `pwsh -File build.ps1` | **2 个目标**全部通过，产出 `build/stc-link.hex` / `build/stc-link-lite.hex`，0 error（SDCC 有既有 warning 126/84，见下） |
| 目标清单 | `make help` | 目标：`all` / `stc-link` / `stc-link-lite` / `clean` |
| Flash / RAM 占用 | `pwsh -File tools/build_report.ps1` | 2 个目标全部产出 `.hex`；Flash 合计 **43,220 B**、`.hex` 合计 **104,235 B**；`stc-link` 31,016 B（47.3%）、`stc-link-lite` 12,204 B（18.6%） |
| 中断向量表 | `python tools/check_vectors.py` | **2 个目标、共 3 个向量**全部正确（`stc-link` 2/2：USB 0x00CB + UART2 0x0043；`stc-link-lite` 1/1：USB 0x00CB） |
| USB 描述符检查 | `python tools/check_cherrydap_image.py` | `build/stc-link.hex` **PASS 72/72**、`build/stc-link-lite.hex` **PASS 69/69**；`--self-test` 14/14 |
| 汇编快路径时序 | 对 `build/obj/full/swd_fast.lst` 逐条按 STC8H 周期表模拟 | 48 clocks/字，相邻下降沿严格 15 clocks（3.01056MHz），低 8 / 高 7；读写数据/奇偶/坏 ACK/idle 0/1/2/5 全部通过 |
| DAP 硬件验收 | `python tools/verify_dap_hw.py --freq 3000000`（烧录后） | **2026-12-14 实板验证（v2，fosc=IRC=45.1584MHz）**：`pyocd list` → `STC-Link CMSIS-DAP`/`F784C9E40A0BCA`；`DAP_Info` vendor `STC-Link`/product `CMSIS-DAP`/FW 2.1.1/caps 0x11/4×64；CPUID `0x410FC241`、halt；RAM 单字 PASS、16 KiB 块写 **100.9** / 读 **102.2** KiB/s；复位 A（`DAP_SWJ_Pins` nRESET）与 B（`DAP_ResetTarget`）均 PASS；CDC 回环本次未接 P1.0–P1.1 短接（按接线差异记 FAIL，USB/CDC 代码未改） |
| SWD 吞吐基准 | `python tools/bench_dap.py --freqs 1M,2M,3M` | 旧固件：1M 46.0/44.8、2M 59.9/58.6、3M 59.9/58.5 KiB/s（3M 被钳到 2M）；**v2**：1M 51.3/48.0、2M 69.2/64.3、**3M 98.5/102.8 KiB/s**（写/读）；3M 相对旧固件 **+64% 写 / +76% 读** |

> SDCC 构建会打印既有 warning（`DAP_config.h` 的 unreachable code、`DAP.c` 的
> `delay` may be used before initialization），不是本次重构引入。

---

## 已知限制

- **3 MHz 快路径只在完整镜像**：`stc-link` 在主机请求 >= 3 MHz 时走 `swd_fast.c` 的
  15-clock/bit 汇编路径；lite 不编快路径（Flash 预算只剩 84 B），仍保持 2 MHz 上限与
  原 C 慢路径。lite 镜像字节与加 3M 快路径前完全一致。
- **3 MHz 快路径的适用范围**：只覆盖 `SWD_Transfer`（SWD 事务）；`SWJ_Sequence` /
  `SWD_Sequence`（line reset、TARGETSEL）仍走慢路径；`DAP_SWD_Configure` 把
  turnaround 设为 1 以外的值时自动回退慢路径（仍正确，只是慢）。3 MHz 档下
  `idle_cycles`（pyOCD 默认 2）也按 15-clock/bit 打，整字共 48 clocks。
- **SWD 吞吐剩余瓶颈在命令层/USB**：3M 时 48 clocks/字 ≈ 15.9 µs 的 SWCLK 只占每字
  ~39 µs 的一部分；其余是 DAP block 循环、`SWD_Transfer` 适配与 USB 往返。v2 已把
  block 命令改成 `__xdata` 指针 + 字节缓冲（去掉通用指针分派和 32 位拼装），再往下
  优化需要重写命令层循环，收益与风险需另行评估。
- **lite 镜像尚未上机**：SWDIO 需改接 **P3.3**；12 KiB 预算只剩 84 B；没有 CDC，
  `DAP_ResetTarget` 只拉 nRESET 脉冲（无 SYSRESETREQ），Keil 软复位路径不适用。
- **Keil (MDK) 客户端复位尚未由用户确认**：探针侧 `DAP_SWJ_Pins` / `DAP_ResetTarget`
  两条复位路径已实板 PASS（本构建机未安装 Keil，客户端需在有 Keil 的机器上确认）。
- **IRAM 栈最坏深度未实测**：完整镜像 223 B / lite 165 B 余量；深调用链仍是风险点。
- **CDC 回环/OpenOCD/200 轮稳定性未在 v2 上复测**：2026-12-13 的旧固件全量结果见
  [docs/DAP.md](docs/DAP.md) §7；v2 只改了 SWD 物理层/快路径与 DAP block 搬运，
  USB 设备栈与 CDC 未改。本次 `verify_dap_hw.py` 的 CDC 回环 FAIL 是因为 P1.0–P1.1
  没有短接（按接线差异处理，不影响核心检查退出码）。
- **不支持 SWO / JTAG / CMSIS-DAP UART 命令**：两个镜像都只做 SWD。
- **序列号 = 纯芯片唯一 ID**：CHIPID 前 7 字节的 14 位十六进制串，读不到时回落
  `STC8H8K64U`；pyOCD 的 `Board ID … is not recognized` 仅为提示。
- **主频必须一致**：STC-ISP 的 IRC 与 `FOSC`（默认 45.1584MHz）不一致时，CDC
  波特率/SWD 延时都会按错误主频换算（USB 本身用独立的 IRC48M）。若误选 24MHz，
  功能仍可能通过但 bench 约 24.5/23.8 KiB/s（1 MHz）、CDC 1 KiB @115200 约
  168.5 ms——**必须选 45.1584MHz**。
- **`stc8h-template/` 仅参考**：不参与任何构建；其内部内容（包括旧构建文件）保持原样。
- **文档历史存档**：[docs/CHERRYUSB.md](docs/CHERRYUSB.md)、[docs/PORTING.md](docs/PORTING.md)
  是历史/通用资料，其中的旧构建方式与旧路径**不适用当前构建**。

---

## 相关文档

- 构建环境、命令、SDCC PATH 坑、产物与 RAM/Flash 占用：[docs/BUILD.md](docs/BUILD.md)
- 目录结构与扁平工程布局：[docs/STRUCTURE.md](docs/STRUCTURE.md)
- CMSIS-DAP v2 固件的构建/烧录/引脚/主机使用：[src/README.md](src/README.md)
- SWD 物理层、主机工具、复位与验证状态：[docs/DAP.md](docs/DAP.md)
- USB 设备栈（端点模型、EP0、MS OS 2.0、并发）：[docs/USBDEV.md](docs/USBDEV.md)
- 移植规范与历史存档：[docs/PORTING.md](docs/PORTING.md)、[docs/CHERRYUSB.md](docs/CHERRYUSB.md)
