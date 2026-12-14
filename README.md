# STC-Link

STC8H8K64U（8051 核，64 KB Flash / 256 B IRAM / 8 KB XRAM，USB 全速设备）上的
**CMSIS-DAP v2（bulk）调试器固件**工程，使用 **GNU make + SDCC 4.6（mcs51）+ C11**
构建。仓库只编译 `src/` 下的自包含 DAP 工程（扁平布局，**24 个文件全部在根目录**，
无子目录），产出 **2 个镜像**：

| 目标 | 产物 | Flash | XRAM | IRAM 栈余量 | 说明 |
| --- | --- | --- | --- | --- | --- |
| `stc-link` | `build/stc-link.hex`（74,799 B） | **31,016 B（47.3%）** | 1,079 B | 223 B | DAP v2 bulk + CDC ACM 复合（3 接口/5 端点，WinUSB + usbser，MS OS 2.0）；含 **3 MHz 汇编 SWD 快路径** |
| `stc-link-lite` | `build/stc-link-lite.hex`（29,436 B） | **12,204 B（99.3%）** | 400 B | 165 B | 仅 DAP v2 bulk（2 接口 + IAD），SWDIO=P3.3；Flash 硬上限 **12 KiB（12,288 B，余量 84 B）**；不编入快路径 |

- Flash 占比按各自上限计算：`stc-link` 上限 64 KiB，`stc-link-lite` 上限 **12 KiB**。
- 合计：Flash **43,220 B**，`.hex` 合计 **104,235 B**。
- `stc-link` SHA256：`F935FC7497A201A11ED93BC82891A6ACD7359D96177A8E097F88C7CB606DA50C`
- `stc-link-lite` SHA256：`07183F02DA5EA557A171D38946A0705052D3E0C14828DD9881BB3EDE529F1C83`
- 两个镜像都用 **fosc = IRC = 45.1584 MHz**（`make FOSC=<Hz>` 可覆盖，必须与 STC-ISP 的
  IRC 一致；USB 时钟由内部 IRC48M 独立提供）。
- 本文档是仓库唯一文档：构建、目录、烧录、SWD 快路径、USB 设备栈、CDC、验证状态、
  故障排查与移植规范全部收在这里。

**最新实板验证（2026-12-15，fosc = IRC = 45.1584 MHz）**：3 MHz 请求档 **写 98.5 / 读 102.5
KiB/s**；RAM 读写、复位 A/B 全 PASS；P1.0–P1.1 短接后 CDC 回环 9 种长度 @115200 全 PASS，
1 KiB 绝对时序 9600/115200/230400/460800 = 1072.4/89.8/45.3/22.5 ms；详见 §9。

---

## 目录

1. [快速开始](#1-快速开始)
2. [项目概览与性能摘要](#2-项目概览与性能摘要)
3. [构建与测试工具](#3-构建与测试工具)
4. [目录结构与维护约定](#4-目录结构与维护约定)
5. [烧录、引脚与 USB 身份](#5-烧录引脚与-usb-身份)
6. [SWD 物理层、3 MHz 汇编快路径与命令层](#6-swd-物理层3-mhz-汇编快路径与命令层)
7. [串口 CDC 桥](#7-串口-cdc-桥)
8. [USB 设备栈（STC8H 专用）](#8-usb-设备栈stc8h-专用)
9. [验证状态](#9-验证状态)
10. [已知限制与常见问题](#10-已知限制与常见问题)
11. [SDCC 移植规范](#11-sdcc-移植规范)
12. [参考](#12-参考)

---

## 1. 快速开始

构建只使用仓库根目录的 `Makefile`：先设置 `SDCC_BIN` 指向 SDCC 的 bin 目录（需同时
包含 `sdcc` 与 `cc1`），再执行 `make`。

```powershell
cd D:\repo\STC-Link
$env:SDCC_BIN = "C:/path/to/sdcc/bin"
make                                    # 构建两个镜像
make FOSC=45158400                      # 覆盖主频（需与 STC-ISP IRC 一致）
make stc-link                           # 只构建完整镜像
make stc-link-lite                      # 只构建精简镜像
make clean                              # 清理后重建：先 make clean 再 make
```

Linux/macOS 下把设置环境变量改为 `export SDCC_BIN=/path/to/sdcc/bin` 即可。

```bash
export SDCC_BIN=/path/to/sdcc/bin
make
```

烧录后实板验收 / 3M 吞吐测试（需要 pyOCD / pyserial 与 STM32 目标）：

```powershell
python tools/verify_dap_hw.py --size 16384 --freq 3000000
python tools/bench_dap.py --size 16384 --freqs 1M,2M,3M --latency
```

> `stc8h-template/` 只是**参考模板，不参与任何编译**。烧录探针固件需**手动**完成：
> STC-ISP 选 `STC8H8K64U`，IRC 选 45.1584 MHz，勾选「复位脚用作 I/O 口」，并在
> **冷启动时把 P3.2（SWCLK）拉低**进入 `(HID1) USB-Writer`，再点「下载/编程」。
> 详见 §5.1。

---

## 2. 项目概览与性能摘要

### 2.1 两个镜像

| 目标 | 形态 | 端点 | 命令层 | 用途 |
| --- | --- | --- | --- | --- |
| `stc-link` | DAP v2 bulk + CDC ACM 复合：3 接口 / 5 端点，98B 配置，`EF/02/01` + IAD，MS OS 2.0 | EP1 OUT / EP2 IN（64B）+ EP3 IN（16B）/ EP4 OUT / EP5 IN | `DAP.c`（DAP 2.1.1，含 block 优化） | SWD 调试 + 一路虚拟串口桥到目标 UART2；含 3M 快路径 |
| `stc-link-lite` | DAP-only：2 接口 + IAD，49B 配置，MS OS 2.0 | EP1 OUT / EP2 IN（64B） | `main_lite.c`（DAP 2.1.0 SWD 子集已合并） | 只要 SWD 调试的场合；Flash 预算 12 KiB，SWDIO 改到 P3.3；不编快路径 |

- 两镜像共用 `src/stc_usb_dev.c` 设备栈、`stc-link` 的描述符/板级代码与 SWD 物理层；
  差别在命令层、CDC 桥、优化选项和 SWD 引脚。
- 完整镜像 `optimize="speed"` + `SWD_UNROLL=1` + `swd_fast.c`；lite 为
  `optimize="size"` 且不展开（`SWD_UNROLL=0`）。
- `stc-link-lite` 不链接完整命令层，也没有 CDC 与目标软复位；`DAP_ResetTarget`
  只拉 nRESET 脉冲。**lite 镜像硬件尚未验证**（SWDIO=P3.3、nRESET-only 复位）。

### 2.2 性能与关键指标（实板，fosc = IRC = 45.1584 MHz）

| 指标 | 结果 |
| --- | --- |
| 3 MHz 请求档 | **写 98.5 / 读 102.5 KiB/s**（39.6/38.1 µs/字，`bench_dap.py` 口径） |
| 1 MHz / 2 MHz 请求档 | 51.3/48.0、69.2/64.3 KiB/s |
| 3M SWCLK | **15 clocks/bit = 3.01056 MHz**，低 8 / 高 7；整字 **48 clocks**（≈15.9 µs） |
| 3M 波形均匀性 | 请求/turnaround/ACK/数据/奇偶/idle 全部同一 15-clock 模板；SLogic16 抓取每个字 48 个连续 clocks，burst 15.8–15.9 µs 一致 |
| RAM 16 KiB 块读写（verify，3M） | **写 100.8 / 读 102.1 KiB/s**（38.8/38.3 µs/字） |
| 复位 | `DAP_SWJ_Pins` nRESET 与 `DAP_ResetTarget`（SYSRESETREQ）均 PASS |
| CDC 回环（P1.0–P1.1 短接） | 9 种长度 @115200 全对；1 KiB @9600/115200/230400/460800 = 1072.4/89.8/45.3/22.5 ms |
| 并发（3M SWD + CDC @230400 1 KiB 回环） | CDC 87/87 次全对；SWD 吞吐降为 75.8/79.0 KiB/s（UART2 中断与 SWD 共用主循环/中断资源） |
| 资源占用 | 完整镜像 31,016 B Flash（64 KiB 的 47.3%）/ 1,079 B XRAM / 223 B 栈；lite 12,204 B（12 KiB 的 99.3%，余 84 B）/ 400 B / 165 B |

> 逐档与 CDC/波形证据见 §9。lite 未上机；OpenOCD / 200 轮稳定性本轮未复测。

### 2.3 设计要点

- **USB 设备栈**：单文件 `src/stc_usb_dev.c`（约 1000 行），直接驱动 STC8H8K64U 的
  USB 控制器；无中间层/OSAL/回调表。端点由 `src/usb_desc.c` 的静态表
  `usb_dev_ep_cfg[]` 决定。
- **DAP 命令层**：`DAP.c`（CMSIS-DAP 2.1.1，仅完整镜像）；lite 为 `main_lite.c` 内的
  DAP 2.1.0 SWD 子集。
- **SWD 物理层**：`swd_phys.c` C 位翻转慢路径（1M/2M，两个镜像共用）；完整镜像
  `swd_fast.c` 提供 3 MHz 汇编快路径（15 clocks/bit、48 clocks/字、低 8/高 7）。
- **CDC 桥**：`cdc_bridge.c` 把 EP4 OUT / EP5 IN 桥到 UART2（P1.0/P1.1），
  DTR/RTS = P3.5/P3.3，两个 128 B 环 + 8 位索引，主循环轮询 + UART2 中断。
- **序列号**：芯片唯一 ID（CHIPID 前 7 字节，14 位十六进制；读不到回落
  `STC8H8K64U`），USB iSerialNumber 与 `DAP_Info(0x03)` 同串。
- **不实现**：JTAG、SWO、CMSIS-DAP UART 命令、DAP v1 HID、UF2/bootloader、
  USB 高速；`@STCISP#`/`IAP_CONTR=0x60` 不停电下载也未实现（重烧需 P3.2 冷启动进
  USB-ISP，见 §5.1）。

---

## 3. 构建与测试工具

### 3.1 环境要求

| 依赖 | 版本/说明 |
| --- | --- |
| SDCC | 4.6+（mcs51；`sdcc` 与 `cc1` 必须位于同一个 bin 目录） |
| GNU make | `make` 或 MinGW 的 `mingw32-make` |
| Python | 3.8+（仅 `tools/` 测试脚本需要） |
| pyOCD / pyserial | 仅 `tools/verify_dap_hw.py` / `bench_dap.py` 硬件测试需要（`pip install pyocd pyserial`） |
| Keil | 不是构建依赖；Keil 客户端复位验证需另机进行 |

```powershell
sdcc --version
make --version
python --version
```

### 3.2 使用 make 构建

`Makefile` 是唯一构建入口，不需要其它构建脚本：

1. 准备 SDCC 4.6+（`sdcc` 与 `cc1` 在同一 bin 目录）和 GNU make；
2. 设置 `SDCC_BIN` 为该 bin 目录（Makefile 会把它放到编译子进程 PATH 最前面）；
3. 在仓库根执行 `make`。

Windows（PowerShell）：

```powershell
$env:SDCC_BIN = "C:/path/to/sdcc/bin"
make
```

Linux/macOS：

```bash
export SDCC_BIN=/path/to/sdcc/bin
make
```

输出末尾应类似：

```text
-> build/stc-link.hex
-> build/stc-link-lite.hex
```

> SDCC 构建会打印既有 warning（`DAP_config.h` 的 unreachable code、`DAP.c` 的
> `delay` may be used before initialization），不是构建失败。

### 3.3 常用 make 命令

以下命令都在**仓库根目录**执行：

| 目的 | 命令 | 说明 |
| --- | --- | --- |
| 全量构建 | `make` | 构建两个镜像 |
| 只构建完整镜像 | `make stc-link` | DAP v2 + CDC ACM 复合 |
| 只构建精简镜像 | `make stc-link-lite` | 仅 DAP v2 bulk，SWDIO=P3.3 |
| 并行构建 | `make -j4` | 按 CPU 核数调整 |
| 覆盖主频 | `make FOSC=<Hz>` | 必须与 STC-ISP 的 IRC 一致 |
| 清理构建产物 | `make clean` | 删除 `build/` |
| 查看 Makefile 用法 | `make help` | 目标/变量速查 |

### 3.4 Makefile 配置

构建规则全部在仓库根 `Makefile` 里：

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `SDCC_BIN` | （必须设置） | SDCC bin 目录；Makefile 把该目录放在子进程 PATH 最前面 |
| `FOSC` | `45158400` | 主频（Hz），写入 `-DMAIN_Fosc=...UL`；必须与 STC-ISP IRC 一致 |
| `SRCDIR` / `OUTDIR` / `OBJDIR` | `src` / `build` / `build/obj` | 源码目录、产物与中间 `.rel` 目录 |
| `INCLUDES` | `-Isrc` | 头文件搜索路径（扁平 `src/`） |
| `FULL_SRCS` | `src/main.c src/cdc_bridge.c src/board.c src/swd_phys.c src/swd_fast.c src/usb_desc.c src/stc_usb_dev.c src/DAP.c` | 完整镜像源文件（含 3 MHz 汇编快路径） |
| `LITE_SRCS` | `src/main_lite.c src/board.c src/swd_phys.c src/usb_desc.c src/stc_usb_dev.c` | 精简镜像源文件（不编快路径） |

公共编译选项：`-mmcs51 --std=c11 --model-large --disable-warning 110`；
完整镜像额外 `-DDAP_LITE=0 -DDAP_VARIANT_CDC=1 -DSWD_UNROLL=1 --stack-auto --opt-code-speed`；
lite 额外 `-DDAP_LITE=1 -DDAP_VARIANT_CDC=0 --opt-code-size`。
链接选项：完整镜像 `--code-size 65536 --iram-size 256 --xram-size 8192 --out-fmt-ihx --stack-auto`；
lite 镜像 `--code-size 12288 --iram-size 256 --xram-size 8192 --out-fmt-ihx`（12 KiB 硬上限）。

`swd_fast.c` 的两条快路径函数是 inline `__asm`（SDCC 直接生成 CSEG 代码，不需要
额外的 `.asm` 汇编规则）；`Makefile` 只把 `src/swd_fast.c` 加进 `FULL_SRCS`，lite
完全不编译。镜像差异由 Makefile 的 `-D` 宏（`DAP_LITE` / `DAP_VARIANT_CDC`）和
源文件列表控制。

### 3.5 SDCC 的 PATH 坑（重点）

**现象**：PATH 里只有 scoop 的 `sdcc.exe` 转发器、没有真实 SDCC `bin` 目录时：

```text
sdcpp.exe: fatal error: cannot execute 'cc1': CreateProcess: No such file or directory
```

**原因**：`sdcc` 驱动不是单文件程序，它会**按名字**启动自带的 `sdcpp`、`cc1` 等
子进程；"`sdcc` 命令能用"不等于工具链可用，必须让 **SDCC 的 bin 目录本身** 出现在
PATH 里。Windows 上 scoop 的 `shims` 目录只有 `sdcc.exe` 转发器，没有 `cc1.exe`。

**本工程的处理**：

- `SDCC_BIN` 必须指向同时包含 `sdcc(.exe)` 与 `cc1` 的真实 bin 目录；
- `Makefile` 要求 `SDCC_BIN` 非空，并把它放到编译子进程 PATH 最前面
  （`export PATH := $(SDCC_BIN);$(PATH)`）。

```powershell
$env:SDCC_BIN = "C:/path/to/sdcc/bin"
make
```

如果目录不合法（缺 `sdcc` 或 `cc1`），编译会报找不到 `cc1`；请检查 `SDCC_BIN`。

### 3.6 构建产物

所有最终产物在仓库根 **`build/`**：

| 文件 | 内容 | 用途 |
| --- | --- | --- |
| `build/stc-link.hex` | 完整镜像（74,799 B） | STC-ISP 烧录（IRC 45.1584 MHz） |
| `build/stc-link-lite.hex` | 精简镜像（29,436 B） | STC-ISP 烧录（IRC 45.1584 MHz） |
| `build/stc-link.mem` / `build/stc-link-lite.mem` | 链接后的内存布局（IRAM 图、栈余量、IRAM/XRAM/FLASH 的 Size 与 Max） | 判断 RAM/Flash 占用的第一手依据 |
| `build/stc-link.map` / `build/stc-link-lite.map` | Asxxxx 链接器分页列表：各 area 大小、全局符号地址（含所在模块） | 定位函数/变量的 Flash 占用、核对符号地址 |
| `build/stc-link.lk` / `build/stc-link-lite.lk` | 链接器输入文件列表/尺寸上限 | 查目标链了哪些源码 |
| `build/obj/{full,lite}/*.rel` | 各源文件的目标文件（中间产物） | 增量构建；可随时删除重建 |

- 当前工程**不使用任何预编译库**：USB 设备栈、DAP 命令层、CDC 桥都以源码形式在
  `src/` 内参与构建。
- 当前 Flash/XRAM/栈：`stc-link` 31,016 B（47.3%，上限 64 KiB）/ 1,079 B / 223 B；
  `stc-link-lite` 12,204 B（99.3%，上限 12 KiB，余 84 B）/ 400 B / 165 B。

### 3.7 怎么看 RAM / Flash 占用

构建后直接读 `build/*.mem`；以 `build/stc-link-lite.mem` 为例：

```text
Stack starts at: 0x5b (sp set to 0x5a) with 165 bytes available.

Other memory:
   Name             Start    End      Size     Max
   ---------------- -------- -------- -------- --------
   PAGED EXT. RAM                         0      256
   EXTERNAL RAM                         400     8192
   ROM/EPROM/FLASH  0x0000   0x2fab    12204    12288
```

- `ROM/EPROM/FLASH`：Flash 已用 / `--code-size` 上限（完整镜像 65536；lite 12288，
  即 12 KiB 预算）。
- `EXTERNAL RAM`：xRAM（xdata）已用 / 上限（8192）。
- `PAGED EXT. RAM`：pdata 区（本工程未使用，通常为 0）。
- `Internal RAM layout`：256 B 内部 RAM 的逐字节占用图；`Stack starts at ...`
  是栈起点与剩余空间（完整镜像 0x21 起 223 B；lite 0x5b 起 165 B）。
- 链接失败时 `.mem` 会出现 `ERROR: Couldn't get N bytes allocated...` 且不产出 `.hex`；
  所以"有 `.mem`"不等于构建成功，请看 `.hex` 或 make 退出码。

**定位符号**：`.map` 的 `Value Global Global Defined In Module` 表列出全局符号地址
与所属模块，例如 `C: 000000D4 _main main`；相邻符号地址之差≈前一个函数/数据体积，
可用来定位"哪个函数吃掉了 Flash"。

**核对链接输入**：`Get-Content build\stc-link.lk` 可看到尺寸上限与本次链接的全部
`.rel` 文件，便于确认编进了哪些源码。

### 3.8 测试工具

`tools/` 只保留面向使用者的两个测试脚本，不包含开发/构建辅助工具：

| 脚本 | 用途 | 常用命令 |
| --- | --- | --- |
| `tools/verify_dap_hw.py` | 烧录后一键硬件验收：探针识别、目标会话、RAM 读写、复位、CDC 回环 | `python tools/verify_dap_hw.py --freq 3000000` |
| `tools/bench_dap.py` | SWD 读写吞吐基准（1M/2M/3M 请求，16 KiB 块） | `python tools/bench_dap.py --size 16384 --freqs 1M,2M,3M --latency` |

- 两个脚本依赖 `pyocd` 与 `pyserial`（`pip install pyocd pyserial`）；测试只读写目标
  RAM、不改 Flash（复位测试会触发目标复位）；`bench_dap.py` 会在测前备份、测后恢复 RAM。
- `verify_dap_hw.py` 的 CDC 回环项需要把 **P1.0–P1.1 短接**；未短接时该项记 FAIL，
  不影响核心检查退出码。
- 默认目标为 `stm32f411ce`；其它目标可用 `--target` 指定（`verify_dap_hw.py` 的
  复位检查读取 Cortex-M 的 DHCSR 寄存器）。

### 3.9 构建与验收步骤

1. **构建**：设置 `SDCC_BIN` 后执行 `make`，确认产出 `build/stc-link.hex` 与
   `build/stc-link-lite.hex`。
2. **烧录**：按 §5.1 用 STC-ISP 手动烧录。
3. **硬件验收**：`python tools/verify_dap_hw.py --freq 3000000`（核心检查退出码 0；
   可选 `--size 65536` / `--skip-reset`）。
4. **吞吐测试**：`python tools/bench_dap.py --size 16384 --freqs 1M,2M,3M --latency`。

### 3.10 构建故障排查

| 现象 | 原因 / 处理 |
| --- | --- |
| `sdcpp.exe: fatal error: cannot execute 'cc1'` | SDCC bin 目录不在子进程 PATH（§3.5）；把 `SDCC_BIN` 指向含 `sdcc` 与 `cc1` 的真实 bin 目录 |
| `未设置 SDCC_BIN：请先设置 SDCC 的 bin 目录...` | 设置 `SDCC_BIN` 后再执行 `make` |
| 找不到 make / mingw32-make | 安装 GNU make（MinGW/MSYS2）并确保在 PATH 中 |
| `ERROR: Couldn't get N bytes allocated in internal RAM for area DSEG.` | 内部 RAM 不足：减少全局变量/缓冲区，大数组放 `__xdata` |
| 某目标没有 `.hex` | 看 make 输出与对应 `.mem` 里的 `ERROR:` 原因 |
| `make clean` 失败（exit 32） | VS Code LSP/索引或 STC-ISP 等可能短暂占用 `build/`；关闭占用或稍后重试 |
| 改了代码但产物没更新 | 用 `make <目标>` 增量构建；异常时 `make clean` 后重新 `make` |
| 清理后 `.hex` 全没了 | 正常：`build/` 可完全从源码重建 |
| 模板目录会不会被编译 | 不会：`stc8h-template/` 只是参考模板，构建只进 `src/` |

---

## 4. 目录结构与维护约定

### 4.1 总览

```text
STC-Link/
├── Makefile                   # 构建规则：FOSC、源文件列表（src/*.c）、输出 build/
├── .gitignore                 # 忽略 build/、编辑器产物等
├── README.md                  # 本文档（构建/烧录/SWD/USB/CDC/验证/移植规范）
├── src/                       # 自包含 DAP 工程（扁平，无子目录；唯一参与编译的目录，24 个文件）
│   ├── main.c                 #   完整镜像：启动/主循环/看门狗/UART2 向量/DAP 队列与轮询/LED
│   ├── main_lite.c            #   lite 镜像：启动/单包主循环/IRQ suspend/STALL 桩 + DAP 命令层
│   ├── DAP.c/.h               #   DAP 命令层（仅完整镜像；含 block 传输优化）
│   ├── DAP_config.h           #   命令层配置：引脚/NRESET/LED/包长/字符串
│   ├── cdc_bridge.c/.h        #   完整镜像的 CDC ACM ↔ UART2 桥
│   ├── usb_desc.c/.h          #   描述符 + 端点表；完整镜像的类请求钩子也在 usb_desc.c
│   ├── usb_ident.h            #   USB 身份串（描述符与 DAP_Info 共用）
│   ├── stc_usb_dev.c/.h       #   STC8H 专用 USB 设备栈
│   ├── board.c/.h             #   板级引脚、LED、NRESET、DTR/RTS、芯片唯一 ID、毫秒延时
│   ├── swd_phys.c/.h          #   SWD C 位翻转慢路径（1M/2M）+ 命令层适配/目标软复位
│   ├── swd_fast.c/.h          #   3 MHz SWD 汇编快路径（仅完整镜像；15-clock/bit）
│   ├── config.h               #   主频等全局配置
│   ├── stc8h.h                #   SDCC 版 SFR/位定义
│   ├── compiler.h             #   编译器抽象（STC_ISR / STC_NOP / 存储空间）
│   ├── defs.h                 #   语义宏（SUCCESS/ENABLE/...）
│   └── sdcc_compat.h          #   DAP 命令层源码的 SDCC 兼容层
├── tools/                     # 面向使用者的测试脚本（verify_dap_hw.py / bench_dap.py）
└── stc8h-template/            # 参考模板（不参与编译；内部内容原样保留，含 STC8H.pdf）
```

`build/`、`.cache/` 是自动生成/本地目录（已忽略），可随时删除重建。
`docs/` 与 `src/README.md` 已合并进本文档；SDCC/Keil 移植规范见 §11。

### 4.2 `src/` 文件职责

| 文件 | 职责 |
| --- | --- |
| `main.c` | 完整镜像启动顺序、主循环、看门狗、UART2 向量声明；**DAP bulk 队列/轮询与 LED 维护也在这里**（原 `dap_main.c` 已合并） |
| `main_lite.c` | lite 镜像启动顺序、单包主循环、USB IRQ suspend 保护、`usb_app_class_setup()` STALL 桩；**lite 的 DAP 2.1.0 SWD 子集命令层也已合并进此文件** |
| `DAP.c/.h` | DAP 命令层（仅完整镜像）；`DAP_SWD_TransferBlock` 已做 `__xdata` + 字节缓冲优化 |
| `DAP_config.h` | DAP 命令层的 STC8H 配置：引脚/NRESET/LED/包长、`CPU_CLOCK=MAIN_Fosc` |
| `cdc_bridge.c/.h` | 完整镜像的 CDC ACM ↔ UART2 桥（类请求 + 两个 128B 环 + ZLP） |
| `usb_desc.c/.h` | 设备/配置/BOS/MS OS 2.0/字符串描述符 + 端点表（98B / 49B 两分支）；**完整镜像的 `usb_app_class_setup()` 也在 `usb_desc.c` 末尾**（原 `usb_app_hooks.c` 已合并） |
| `usb_ident.h` | USB 厂商/产品/接口字符串（描述符与 `DAP_Info` 共用） |
| `stc_usb_dev.c/.h` | STC8H 专用 USB 设备栈：寄存器层、EP0、标准/类/厂商请求、端点轮询、USB ISR |
| `board.c/.h` | 引脚模式、LED、NRESET、DTR/RTS、毫秒延时、芯片唯一 ID 序列号 |
| `swd_phys.c/.h` | SWD C 位翻转慢路径（1M/2M，两镜像共用）+ 命令层适配与目标软复位（`#if !DAP_LITE`） |
| `swd_fast.c/.h` | 3 MHz SWD 汇编快路径（仅完整镜像；15-clock/bit、低 8/高 7、48 clocks/字） |
| `config.h` | 主频等公共配置（`MAIN_Fosc` 由 Makefile 的 `FOSC` 注入） |
| `stc8h.h` | SDCC 版 SFR/位定义 |
| `compiler.h` | `STC_ISR` / `STC_NOP` / 存储空间关键字等编译器抽象 |
| `defs.h` | 语义宏（`TRUE/FALSE/ENABLE/DISABLE/SUCCESS/FAIL` 等） |
| `sdcc_compat.h` | DAP 命令层源码的 SDCC 兼容层 |

### 4.3 Makefile 目标

| 目标 | 源文件 / 选项 |
| --- | --- |
| `stc-link`（完整） | `src/main.c src/cdc_bridge.c src/board.c src/swd_phys.c src/swd_fast.c src/usb_desc.c src/stc_usb_dev.c src/DAP.c`；`-DDAP_LITE=0 -DDAP_VARIANT_CDC=1 -DSWD_UNROLL=1 --stack-auto --opt-code-speed` |
| `stc-link-lite`（精简） | `src/main_lite.c src/board.c src/swd_phys.c src/usb_desc.c src/stc_usb_dev.c`；`-DDAP_LITE=1 -DDAP_VARIANT_CDC=0 --opt-code-size` |
| `all` / `clean` / `help` | 默认目标 / 删除 `build/` / 用法提示 |

公共：`-mmcs51 --std=c11 --model-large --disable-warning 110 -Isrc -DMAIN_Fosc=$(FOSC)UL`；
链接选项：完整镜像 `--code-size 65536 --iram-size 256 --xram-size 8192 --out-fmt-ihx --stack-auto`；
lite 镜像 `--code-size 12288 --iram-size 256 --xram-size 8192 --out-fmt-ihx`。输出到
`build/`（中间 `.rel` 在 `build/obj/`）。镜像差异由 `-D` 宏与源文件列表控制。

### 4.4 `tools/` 与 `stc8h-template/`

- `tools/`：只保留面向使用者的两个测试脚本（`verify_dap_hw.py` / `bench_dap.py`），
  清单见 §3.8。
- `stc8h-template/`：参考模板，**不参与任何编译**，内部内容（含 `STC8H.pdf` 手册）
  保持原样。

### 4.5 维护约定（改代码前先读）

1. 当前只构建 `src/`；新增源文件放到该目录，并加入 Makefile 的 `FULL_SRCS`
   和/或 `LITE_SRCS`。
2. `usb_desc.c` 同时包含完整镜像的类请求钩子（`#if DAP_VARIANT_CDC`）；lite 的
   STALL 桩在 `main_lite.c`，不要重复定义。
3. 两个镜像共用大部分 `.c`，用源文件列表与 `DAP_LITE` 宏隔离差异；不要把只属于
   完整镜像的文件编进 lite（12 KiB 预算，当前只剩 84 B）。
4. 改完代码后执行 `make` 构建，烧录后跑 `tools/verify_dap_hw.py`（测试工具）。
5. `stc8h-template/` 只读参考，不要修改或把它加入构建。
6. **`main.c` 是完整镜像的 main + DAP 队列/轮询/LED**；精简镜像对应逻辑在
   `main_lite.c`。
7. **USB 设备栈的并发前提**：完整镜像用 `--stack-auto`，主循环与 USB ISR 共享函数
   必须有软栈；lite 不开 `--stack-auto`，靠 `main_lite.c` 在处理命令期间
   `usb_dev_irq_suspend()/resume()` + 设备栈 `usb_lock()` + 无 UART2 ISR。
8. **主频**：Makefile `FOSC` 同时写 `-DMAIN_Fosc=` 与链接宏；改 IRC 时必须同步。
9. **栈余量**：完整镜像 223 B、lite 165 B；大局部数组一律放 `__xdata`。
10. **3 MHz 快路径（`swd_fast.c`）维护**：
    - `__asm` 块里的注释**只写 ASCII**：SDCC 会把中文转成很长的 `\Uxxxxxxxx`，
      ASXXXX 的注释行缓冲会溢出（实测 assembler 崩溃）；
    - 汇编里的 `.rept N` / `.macro` 结束符都是 **`.endm`**（不是 `.endr`；用 `.endr`
      会静默吞掉后面的代码）；
    - 两个 asm 函数没有 C 局部变量、不碰 `_bp`/SP、直接 `ret`；不要往里加 C 变量
      （SDCC 不知道 inline asm 的 clobber，会把 C 变量留在 R 寄存器里）；
    - 指令条数就是时序：任何增删都要同步补 NOP，保持每拍 15 clocks（低 8 / 高 7）；
      改完用 `-S` 生成 asm，按 STC8H 指令表逐条核算并用列表模拟器核对；
    - `SWD_Transfer` 的 `data` 参数是 **`__data` 指针**（DAP.c/软复位的局部量都在
      内部 RAM）；`DAP_SWD_TransferBlock` 的 request/response 假定在 **xdata**（USB
      队列/ExecuteCommands 包内），若新增调用方传栈上缓冲需重新审视；
    - 快路径只由 `DAP_Data.fast_clock`（`swd_set_clock` 在 >=3 MHz 时置位）+
      turnaround==1 触发；lite 不链接 `swd_fast.c`，改共享代码时用 SHA256 确认 lite
      hex 未变。

---

## 5. 烧录、引脚与 USB 身份

### 5.1 烧录（STC-ISP，手动）

1. 芯片选 `STC8H8K64U`，打开对应 `.hex`（完整镜像 `build/stc-link.hex`）；
2. 硬件选项：**IRC 频率必须等于 `FOSC`**（默认 **45.1584 MHz**；两者不一致时
   CDC 波特率、延时和 SWD 时序都会按错误主频换算）。USB 时钟由内部 IRC48M
   独立提供，不受该选项影响；
3. 勾选「复位脚用作 I/O 口」（P5.4 出厂是 RST，不勾选则 NRESET 不受控）；
4. **进 USB-ISP**：STC8H8K64U 需要**冷启动时把 P3.2（=SWCLK）拉低**（短接到 GND），
   再给探针上电/插 USB，约 1 秒后松开；STC-ISP 出现 `(HID1) USB-Writer` 后选择它并
   点「下载/编程」，完成后探针重新枚举为 CMSIS-DAP。
   - 本固件**没有**实现 `@STCISP#` / `IAP_CONTR=0x60` 不停电下载；只重新插拔 USB 会
     直接回到用户固件，不会进入 ISP；
   - STC8H 的 USB-ISP 冷启动入口要求 P3.2 为低；本固件没有 IAP_CONTR 软复位进 ISP
     的代码，且 USB 用户程序热复位不会自动重枚举；
   - 若探针不再响应，先断电重上电；必要时按上述方法进入 ISP 重新烧录。

> 本仓库不提供自动烧录脚本；固件重烧由人工手动完成。烧录记录可在
> `C:\Users\lab\Downloads\AiCube-ISP-v6.97D\stcisp_log\` 查看（成功时 `ISPRESULT : 0`，
> 日志含 FILENAME/FILESIZE/CODESIZE/CHECKSUM/MCUID/ISPMODE）。

### 5.2 引脚与时钟

| 引脚 | 功能 | 适用镜像 | 说明 |
| --- | --- | --- | --- |
| P3.2 | SWCLK | 两个 | 推挽输出，空闲高；也是 USB-ISP 入口脚（冷启动拉低） |
| P3.4 | SWDIO | **仅 `stc-link`** | 推挽输出 ↔ 准双向输入动态切换 |
| P3.3 | SWDIO | **仅 `stc-link-lite`** | lite 无 CDC，P3.3（全功能镜像的 RTS）空出来改作 SWDIO |
| P5.4 | NRESET | 两个 | 准双向（等效开漏 + 弱上拉），需在 STC-ISP 勾选「复位脚用作 I/O 口」 |
| P3.6 | LED_DAP | 两个 | 低电平点亮，`DAP_HostStatus(CONNECTED)` 控制 |
| P3.7 | LED_UART | 全功能 | UART2 活动指示 |
| P1.0 / P1.1 | RxD2 / TxD2 | 全功能 | CDC 串口桥（目标 UART2）；回环自检时短接 P1.0–P1.1 |
| P3.5 / P3.3 | DTR / RTS | 全功能 | CDC 流控，低有效；lite 的 P3.3 是 SWDIO，不能接 RTS |
| P3.0 / P3.1 | USB D-/D+ | 两个 | 由 USB 外设接管 |

**主频（`fosc`，默认 45.1584 MHz）**：

- 两个镜像共用 Makefile 的 `FOSC`（默认 `45158400`）；`make FOSC=<Hz>` 重编即可。
- **默认值已与实板 STC-ISP 的 IRC 确认一致**：CDC 1 KiB 绝对时序
  9600/115200/230400/460800 实测 1072.4/89.8/45.3/22.5 ms，与 45.1584 MHz 理论值
  误差约 +0.5%/+1.0%/+1.9%/+1.1%（USB 本身用独立的 IRC48M）。
- 以后换 IRC 时，`FOSC` **必须与 STC-ISP 的 IRC 完全一致**（CDC 波特率、`DAP_Delay`、
  SWD 半周期换算都按 `MAIN_Fosc` 计算），用同一数值重编两个镜像再烧。
- USB 时钟由内部 IRC48M 提供，与 CPU IRC 独立，换主频不需要改 USB 配置。
- `board_delay_ms()` 按 `MAIN_Fosc / 12000` 自适应，换主频不用改延时。
- 注意：3M 快路径的 15 clocks/bit 按 45.1584 MHz 设计；换主频后实际 SWCLK 会按
  `MAIN_Fosc / 15` 变化（例如 24 MHz 时约 1.6 MHz），需重新评估/烧录。

### 5.3 USB 身份与主机识别

- **VID:PID = `0D28:0204`**，bcdUSB 0x0210，bDeviceClass = `EF/02/01` + IAD（组合设备）；
- 产品串 / 接口串是主机端识别探针所必需的固定名称，统一定义在 `usb_ident.h`，
  描述符与 `DAP_Info` 共用同一份，不要单独改；产品串含 `CMSIS-DAP`；
- **序列号 = 芯片唯一 ID**：CHIPID 前 7 字节的 14 位十六进制（读不到时回落到
  `STC8H8K64U`，实板 `F784C9E40A0BCA`）。USB iSerialNumber 与 `DAP_Info(0x03)` 同串，
  多台探针天然不冲突；同一芯片刷不同固件版本时序列号不变，Windows 可能复用旧设备
  节点 / MS OS 缓存（行为没变时用管理员权限删掉设备节点或换 USB 口即可）；
- 全功能镜像在设备管理器里出现两个功能节点（`STC-Link CMSIS-DAP v2` + `STC-Link CDC`
  (COMx)），lite 只有调试探针一个。

### 5.4 主机侧使用

```bash
pyocd list --probes                          # 应看到 "STC-Link CMSIS-DAP"（0d28:0204）
pyocd cmd -t stm32f411ce -c reset
pyocd gdbserver -t stm32f411ce --port 3333
openocd -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg
```

- 两个镜像的 USB 身份一致；`pyocd list --probes` 显示 `STC-Link CMSIS-DAP`、
  唯一 ID 为芯片序列号（如 `F784C9E40A0BCA`）。
- pyOCD 会把序列号前 4 位当 mbed Board ID，可能打印
  `Board ID XXXX is not recognized`（仅提示，不影响连接；OpenOCD/Keil 不解析该格式）。
- **lite 接线注意**：SWDIO 在 **P3.3**（全功能在 P3.4）；接错线会表现为目标无响应。
- OpenOCD/pyOCD 建议先显式降低 `adapter speed`（如 200 kHz～1 MHz）做首次连接，
  稳定后再提高；完整镜像 3 MHz 起走汇编快路径，实际约 3.01056 MHz（见 §6.3）。
  2 MHz 及以下仍走慢路径（约 1.7 MHz / 1.02 MHz）。
- 目标板必须共地并供电；NRESET（P5.4）建议接到目标复位脚。全功能镜像的
  `DAP_ResetTarget`/`DAP_SWJ_Pins` 会同时发 SYSRESETREQ 与 nRESET 脉冲，lite 只有
  nRESET 脉冲。

---

## 6. SWD 物理层、3 MHz 汇编快路径与命令层

### 6.1 GPIO 模式

- SWCLK：推挽输出，空闲高；`swd_set_clock()` 换档后仍按位翻转。
- SWDIO：输出时推挽、输入时准双向（弱上拉，读引脚得到目标真实电平）。
  **释放总线前锁存器必须是 1**（请求相位最后一拍 park=1；快路径在释放前还显式
  `setb P3.4` 加固），再切准双向，避免强下拉冲突。
- NRESET：准双向，锁存 0 强下拉、锁存 1 弱上拉释放。
- SWDIO 输出/输入切换（`SWDIO_OUTPUT()`/`SWDIO_INPUT()`）只改 P3M0/P3M1 的
  SWDIO 位，不动 P3.0/P3.1（USB）等其它位。

### 6.2 一次 SWD 传输

`SWD_Transfer(req, data)`（慢路径内部为 `swd_transfer()`）按 ARM ADI v5：

1. 8 bit 请求：`start(1), APnDP, RnW, A2, A3, parity, stop(0), park(1)`；
2. 释放 SWDIO，`turnaround` 个空时钟；
3. 读 3 bit ACK（LSB first）；
4. ACK=OK：读时收 32 bit 数据 + parity（**SWCLK 下降沿后、上升沿前采样**），
   再 turnaround；写时 turnaround 后主机驱动 32 bit + parity；
5. `idle_cycles` 个空闲时钟；
6. WAIT/FAULT 按 `data_phase` 补 33 个 dummy 时钟；ACK 非法时 back off。

采样相位是实机踩过的坑：早期写成“拉高后采样”，ACK/数据整体错一位（DPIDR 的
`001b` 被读成 `100b`，pyOCD 报 FAULT ACK）。当前实现与 ARM 参考一致：拉低后立即
采样、再拉高。两镜像的时序改写如果动了这里，必须重新上机验证。

### 6.3 时钟档位与 3 MHz 汇编快路径

**档位选择**：`DAP_SWJ_Clock` 收到 Hz → `Set_Clock_Delay()` 按 `SWD_MAX_HZ` 钳位
（完整镜像 **3 MHz**，lite 2 MHz）→ `swd_set_clock()`：

| 请求档 | 路径 | 实际 SWCLK | 说明 |
| --- | --- | --- | --- |
| >= 3 MHz（含 3M/4M/…） | `swd_fast.c` 汇编快路径（仅完整镜像） | **3.01056 MHz** | 15 clocks/bit，低 8 / 高 7；请求被钳到 3 MHz；`DAP_Data.fast_clock=1` |
| < 3 MHz（1M/2M 等） | `swd_phys.c` C 位翻转慢路径 | 1M 档约 1.02 MHz、2M 档约 1.7 MHz | 保持原标定；`DAP_Data.fast_clock=0` |
| lite（任何频率） | C 慢路径（无快路径） | 上限 2 MHz | Flash 预算 12 KiB，不链接 `swd_fast.c` |

慢路径仍按 `半周期时钟数 = MAIN_Fosc / (2 * hz)` 折算 NOP 轮数（`swd_half_delay`）；
1 MHz 档实测低 370 ns / 高 610 ns（占空比 37.8%），2 MHz 档约 1.7 MHz、占空比失衡。

**3 MHz 快路径（`src/swd_fast.c`，只有完整镜像编入）**：

- 每个 SWCLK 周期固定 **15 个 1T 时钟**（45.1584 MHz / 15 = **3.01056 MHz**）：
  下降沿在 cycle 0、上升沿在 cycle 8，即**低 8 / 高 7**（177 ns / 155 ns）。
- 请求 8 拍、turnaround 1 拍、ACK 3 拍、写/读数据 32 拍、奇偶 1 拍、
  写后 turnaround / 读后 turnaround 1 拍、idle 拍，**全部使用同一个 15-clock
  模板**；整笔传输内每个 SWCLK 周期严格相等，没有慢路径那种占空比失衡。一个 OK 字
  共 **48 clocks**（请求 8 + 转向 1 + ACK 3 + 转向 1 + 数据 32 + 奇偶 1 + idle 2），
  约 15.9 µs。
- 写数据时 SWDIO 在**高电平期 cycle 13/14** 更新（上升沿后保持 6 时钟 ≈133 ns，
  到下一个上升沿前还有 9 时钟 ≈199 ns）；读/ACK 在**低电平期 cycle 7** 采样
  （下降沿后约 7 时钟 ≈155 ns，距上升沿 1 时钟），与慢路径采样相位一致。
- 坏 ACK：ACK 第 3 拍后 `cjne` 跳转到第一个数据拍高电平期里被 `sjmp` 跳过的小桩，
  只打了 12 个 SWCLK 即返回；WAIT/FAULT 的 dummy 数据相位与协议错误退避由
  `swd_phys.c` 的 `swd_finish_bad_ack()` 用慢路径收尾。
- idle 循环用 `DJNZ`：跳转时 3 时钟（12/13/14），下一拍仍 15 周期；最后一次不跳转
  2 时钟后收尾。支持 `idle_cycles` 0..255（pyOCD 请求 2；实测每字 48 clocks 说明
  2 个 idle 拍确实打出来了）。
- 触发条件：`DAP_Data.fast_clock != 0` 且 `swd_turnaround == 1`；主机把 turnaround
  设为 2..4 时自动回退慢路径。`SWJ_Sequence` / `SWD_Sequence`（line reset、
  TARGETSEL）不走快路径，仍用 C 慢路径（不影响正确性）。
- 指令周期依据：STC8H8K64U 技术手册 §13.2 指令表（p1023-1026，实测数据；脚注 [2]
  条件跳转不跳/跳 = 1/3 时钟，[3] DJNZ/CJNE 等 = 2/3 时钟；参考件
  `stc8h-template/STC8H.pdf`）。注意 SDCC 的 `sdas8051` 列表 `[12]/[24]` 周期列
  不是 STC8H 1T 表，不能用来核对。
- **均匀性实测（SLogic16 U3 @10 MS/s，仅 D0=SWCLK）**：完整字 burst 都是 48 个
  连续 SWCLK；抓到的 98 个 burst 中 95 个正好 48 clocks、3 个合并了两个字；
  48-clock burst 跨度 158–159 个采样点 = 15.8–15.9 µs，与 48×15 clocks 吻合
  （10 MS/s 的 100 ns 分辨率不足以精确测单拍占空比，占空比/15 周期由指令表逐条
  核算并对汇编列表做全路径模拟验证；该次 D1 未接入/恒 0，未解 SWDIO）。
- 3 MHz 档下每字 SWCLK 约 15.9 µs，但实测 bench 约 39.6 µs/字：剩余是 DAP block
  循环、`SWD_Transfer` 适配与 USB 往返（当前实现已把 block 命令改为 `__xdata` 指针 +
  字节缓冲，去掉通用指针分派与 32 位移位拼装；SWD_Transfer 的 data 参数也用
  `__data` 指针）。
- **并发 CDC 时**：UART2 中断（以及主循环的 CDC 搬运）会在 SWD 事务之间/期间抢占，
  3M 波形会被拉长、吞吐下降（实测 3M SWD + 230400 CDC 回环时 SWD 降至
  75.8/79.0 KiB/s，CDC 数据仍 0 错误）。要严格均匀的 3M 波形，测试期间应保持
  CDC 空闲；如需在 CDC 活跃时也保持均匀，需要在快路径期间屏蔽 UART2 中断并评估
  115200 以上的丢字节风险（未实现）。

> 吞吐已在实板（fosc = IRC = 45.1584 MHz）上测得最终值（见 §9）；主频由 CDC 绝对
> 时序与 3 MHz 波形周期共同确认。

### 6.4 SWJ_Sequence / SWD_Sequence

- `SWJ_Sequence`：LSB first 移出 `count` 个 bit，结束把 SWDIO 置高；
- `SWD_Sequence`：`info` bit7=1 为读入，bit[5:0]=时钟数（0 表示 64），
  读入按 LSB first 打包，最后不足 8 bit 的对齐方式与 ARM 参考实现一致；
- `DAP_SWD_Sequence`（0x1D）用于 multi-drop TARGETSEL 等场景；完整镜像的命令层
  支持，lite 的 `main_lite.c` 同样提供 `SWD_Sequence` 子集；
- 这两个序列函数在 3M 档下仍走 C 慢路径（不参与 3M 快路径）。

### 6.5 命令层

| 项目 | `stc-link` | `stc-link-lite` |
| --- | --- | --- |
| 命令层 | `DAP.c`（CMSIS-DAP 2.1.1，`src/DAP.c`） | `main_lite.c` 内的 DAP 2.1.0 SWD 子集 |
| Capabilities | SWD + Atomic + 完整命令集（`0x11`） | 仅 SWD（`0x01`） |
| Packet Count / Size | 4 × 64B | 1 × 64B（一次只处理一条命令） |
| JTAG / SWO / UART | 未编译（配置关闭） | 不支持（回 Invalid） |
| ExecuteCommands (0x7F) / QueueCommands | 支持（DAP.c） | 不支持（只处理单条命令） |
| 目标复位 | `DAP_ResetTarget` + nRESET 软复位路径 | 仅 nRESET 脉冲（无 SYSRESETREQ 适配层） |

共同点：SWD-only、64B bulk 报文、`DAP_Info` 身份串来自 `usb_ident.h`，序列号为
纯芯片唯一 ID。

**block 传输优化**（`DAP.c` 的 `DAP_SWD_TransferBlock`）：

- request/response 固定指向 USB 的 xdata 缓冲，改用 `__xdata` 指针，逐字节访问直接
  走 `MOVX @DPTR`，不再经通用指针 `__gptrget/__gptrput` 分派；
- 数据用 4 字节缓冲按小端逐字节收发，去掉 32 位移位拼装；
- 计数/重试次数改用 16 位（取值本来就不超过 16 位）；
- 语义不变：读 block 的 AP posted read、WAIT 重试、最后一个写后的 DP RDBUFF 检查
  都保持原实现。

### 6.6 复位

- **全功能镜像**：`DAP_ResetTarget` 与 `DAP_SWJ_Pins` 拉低 nRESET 都会先通过 SWD
  往目标 `SCB->AIRCR` 写 `SYSRESETREQ`（`swd_write_word()` /
  `swd_soft_reset_target()`，实现在 `swd_phys.c` 的 `!DAP_LITE` 段；AP DRW 请求
  字节 **0x0D**），再拉 P5.4 20 ms。Keil 的复位按钮走 `DAP_SWJ_Pins` 路径，因此
  同样能真正复位。
- **lite 镜像**：没有完整命令层的目标复位适配，`DAP_ResetTarget` 只把 P5.4 拉低再释放
  （纯 nRESET 脉冲），**不做目标 SYSRESETREQ**；如果目标板没接 nRESET，lite 的
  复位不生效。Keil 软复位路径只在全功能镜像上成立。
- 全功能镜像的两条复位路径**已在实板验收中 PASS**（`DAP_SWJ_Pins` nRESET：
  DHCSR `0x00030003` → `0x03010001`；`DAP_ResetTarget`：应答 `0a 00 01`，DHCSR
  `0x01030003` → `0x03010001`）。lite 只有 nRESET 脉冲，**尚未验证**；Keil 客户端
  复位仍待用户实测。

---

## 7. 串口 CDC 桥

仅全功能镜像提供 CDC ACM 串口（`src/cdc_bridge.c`），桥到目标侧 **UART2**：

- 默认 **115200 8N1**；主机改 `SET_LINE_CODING` 会同步改 UART2 波特率（UART2 硬件
  固定 8N1）；波特率换算用 32 位除法，**只在主循环做**（`__divulong` 不可重入），
  SET_LINE_CODING 中断里只置 pending 标志；
- 接线（3.3V TTL，必须共地）：`STC P1.0 (RxD2) ← 目标 TX`、
  `STC P1.1 (TxD2) → 目标 RX`、`GND ↔ GND`；
- `DTR` / `RTS` 分别跟随 P3.5 / P3.3（低有效），可给目标板做复位/BOOT 控制；
  **lite 的 P3.3 是 SWDIO，不能当 RTS 用**；
- 实现要点：两个 128 B 环形缓冲用 8 位索引（8051 上 8 位读写在中断/主循环间原子），
  USB 包在 UART 发送环放得下整包时才取走并 ACK（放不下靠硬件 NAK 背压）；CDC IN 数据
  正好为 64 整数倍时等环空后补 ZLP；SERIAL_STATE 通知跟随 DTR；`usb_app_class_setup()`
  处理 CDC 类请求（SET/GET_LINE_CODING、SET_CONTROL_LINE_STATE、SEND_BREAK），
  lite 里为 STALL 桩；
- **回环自检**：把 **P1.1 与 P1.0 短接**，115200 8N1、关闭流控后做回环。
  2026-12-15 实测（P1.0–P1.1 短接）：
  - `verify_dap_hw.py`：9 种长度（1/8/32/63/64/65/128/200/256 B）@115200 全对；
  - 1 KiB 绝对时序：@9600 1072.4 ms、@115200 89.8 ms、@230400 45.3 ms、
    @460800 22.5 ms，数据全对，与 45.1584 MHz 主频吻合；
  - 并发：在 3M SWD 16 KiB bench 运行的同时做 230400 的 1 KiB 回环，
    CDC 87/87 轮全对（0 错误）；SWD 吞吐 75.8/79.0 KiB/s（空闲时 98.5/102.5 KiB/s）
    （UART2 中断抢占 SWD）。并发细节与限制见 §6.3、§9.3。

---

## 8. USB 设备栈（STC8H 专用）

### 8.1 结论与规模

STC8H8K64U 的 USB 设备栈是**只服务本芯片**的单文件实现（`src/stc_usb_dev.c`，约
1000 行），不使用中间层、注册表或回调结构体。两个 DAP 镜像共用它，差别只在应用层
（命令层 / CDC 桥 / 优化选项）：

| 指标（SDCC 4.6） | `stc-link`（全功能） | `stc-link-lite`（精简） |
| --- | --- | --- |
| 形态 | DAP v2 bulk + CDC ACM 复合（3 接口 / 5 端点，98B 配置 + IAD） | 仅 DAP v2 bulk（2 接口 + IAD，49B 配置） |
| Flash / 占比 | **31,016 B（47.3%，上限 64 KiB）** | **12,204 B（99.3%，上限 12 KiB，余量 84 B）** |
| XRAM | 1,079 B | 400 B |
| IRAM 栈余量 | 223 B（`--stack-auto`） | 165 B（无 `--stack-auto`，见 §8.5） |
| hex | `build/stc-link.hex`（74,799 B） | `build/stc-link-lite.hex`（29,436 B） |
| 命令层 | `DAP.c` 2.1.1（含 block 传输优化） | `main_lite.c` 内的 DAP 2.1.0 SWD 子集 |
| 优化 | `--opt-code-speed` + `SWD_UNROLL=1` + 3M 汇编快路径 | `--opt-code-size`（不编快路径） |

协议栈只有**一个编译单元**，没有中间层、没有注册表、没有回调结构体；函数指针
回调数为 0。

### 8.2 文件

`src/` 扁平布局（构建 include 只有 `-Isrc`）：
`stc_usb_dev.c/.h`（设备栈实现 + API/应用契约）、`usb_desc.c/.h`（描述符 + 端点表 +
完整镜像类请求钩子）、`usb_ident.h`、`cdc_bridge.c/.h`、`main.c`、`main_lite.c`、
`DAP.c/.h`、`DAP_config.h`、`board.c/.h`、`swd_phys.c/.h`、`swd_fast.c/.h`、
`config.h`、`stc8h.h`、`compiler.h`、`defs.h`、`sdcc_compat.h`（职责见 §4.2）。

应用侧：完整镜像用 `usb_desc.c`（98B 复合配置）+ `cdc_bridge.c` + `main.c` +
`DAP.c`；精简镜像用 `usb_desc.c`（49B DAP-only 配置）+ `main_lite.c`（含 lite
命令层），不编译 CDC/钩子。`usb_app_hooks.c` 已合并进 `usb_desc.c` 末尾
（`#if DAP_VARIANT_CDC`）；lite 的 STALL 桩在 `main_lite.c`。

### 8.3 设计

**端点模型**：STC8H8K64U 的 USB 设备控制器 EP0..EP5，**每个端点号只有一组
IN/OUT 寄存器**（`INDEX` 选端点号，`INCSR2.MODE` 决定 FIFO 当 IN 还是 OUT），
`INMAXP/OUTMAXP` 的单位是 **8 字节**。端点固定分配：

| 端点 | 方向 | 用途 | 包长 | 镜像 |
| --- | --- | --- | --- | --- |
| EP0 | 双向 | 控制传输 | 64 | 两个 |
| EP1 | OUT | DAP bulk OUT | 64 | 两个 |
| EP2 | IN | DAP bulk IN | 64 | 两个 |
| EP3 | IN | CDC 通知（interrupt） | 16 | 仅全功能 |
| EP4 | OUT | CDC 数据 OUT | 64 | 仅全功能 |
| EP5 | IN | CDC 数据 IN | 64 | 仅全功能 |

端点号/方向/包长**只写在 app 的静态表** `usb_dev_ep_cfg[]`（`src/usb_desc.c`），
`SET_CONFIGURATION` / 总线复位时设备栈按表写寄存器，不再解析配置描述符。

**EP0 控制传输**：状态只有 `IDLE`（等 SETUP）、`IN`（等主机取走已装包）、`OUT`
（收控制写数据）。

```text
SETUP 到  -> 读 8B（无条件读，不看 COUNT0）-> 分派
  标准请求：GET_DESCRIPTOR / SET_ADDRESS / SET_CONFIGURATION / GET_CONFIGURATION /
            GET_STATUS / SET_FEATURE / CLEAR_FEATURE / GET_INTERFACE / SET_INTERFACE
  类请求  ：直接调用 usb_app_class_setup()（只有 CDC 需要）
  厂商请求：MS OS 2.0（vendor code 0x20）
```

- **IN 数据**：`s_cptr`（code 空间描述符）/ `s_gptr`（XRAM，如 GET_STATUS 的 2 字节）
  / ASCII 字符串三种来源，逐包 ≤64B 直接写 FIFO，不经过 512B 中间缓冲。
- **DATEND**：最后一个数据包（含正好 64B 的包）直接置 `IPRDY|DATEND`；只有当
  "数据长度是 64 的整数倍且小于主机 wLength"时先不置，改由随后的零长度包置。
- **控制写**（仅 `SET_LINE_CODING` 7B）：收进 16B 小缓冲，收齐后 `SOPRDY|DATEND`。
- **EP0 关键顺序（实机踩坑）**：IN 第一包必须先写 `SOPRDY` 复位 FIFO 指针，再写
  FIFO0，最后写 `IPRDY|DATEND`；把 `SOPRDY` 与 `IPRDY` 合并在同一次 CSR0 写会导致
  设备描述符整体错位（Windows 代码 43）。IDLE 状态收到 `OPRDY` 时无条件按 SETUP
  处理，不依赖 `COUNT0==8`。
- **字符串描述符**：ASCII 逐字节转 UTF-16LE；index 0 为 langid；USB 身份串与
  `DAP_Info` 共用 `usb_ident.h`。
- **MS OS 2.0**：BOS 33B + 170B 集合；CompatibleID 套到接口功能子节点；手写字节表
  由 `_Static_assert` 校验长度；注意 `wDescriptorType` 必须是
  `0x0002`（不是 `0x0008`），单接口设备在 Windows 上会代码 28，故 DAP-only 镜像也
  用 2 接口 + IAD 组合设备形态。

**数据端点**：数据端点的 64B 搬运全部在主循环（轮询 `OPRDY`/`IPRDY`），ISR 只做
EP0 控制传输、总线复位和清标志。`usb_ep_in_send`/`usb_ep_out_count`/
`usb_ep_out_fetch` 等通过 `INDEX` 间址访问寄存器；IN 端点忙时返回 -1（主循环重试）；
OUT 端点读 `OUTCOUNT1/2` 后逐字节读 FIFO，再写 0 清 `OPRDY`（ACK 下一包）。

**应用契约**：设备栈不依赖回调结构体，应用通过普通符号/函数与它对接
（`usb_desc.c` 的描述符查询、端点表、`usb_app_class_setup()`；`main.c` 的
`USB_Request`/`USB_Response` 队列；CDC 桥的类请求钩子）。所有接口见
`stc_usb_dev.h`。

### 8.4 STC8H 硬件坑（本实现里必读）

- **USB 寄存器间址**：`USBADR.7 = BUSY`；写地址（读方向地址 bit7=1）→ 等 BUSY 撤销
  → 读写 `USBDAT`；FIFO 地址 `0x20 + 端点号`。所有访问带超时护栏（`reg_wait` 的
  uint8 回绕 = 256 次），避免 SIE 异常时整机卡死。
- **中断标志读一次清全部**：`INTRUSB`/`INTRIN1`/`INTROUT1` 读一次即清；ISR 每轮各读
  一次，读到的值就是本轮事件集合；退出前把 `INDEX` 置 0，保证 EP0 上下文干净。
- **EP0 FIFO 收发共用**：见 §8.3 的 `SOPRDY` 顺序；`SUEND`（Setup End，CSR0.4）的
  清法是写 1 到 CSR0.7（`SSUEND`），清完重读 CSR0 再判断状态机。
- **INCSR1/OUTCSR1 是整字节寄存器**：STALL 请求位（`INSDSTL`/`OUTSDSTL`）与状态位
  （`INSTSTL`/`OUTSTSTL`）是两套位，写回时要保留请求位，否则会误清 STALL 状态；
  `OUTCLRDT` 会连带清 `OPRDY`，清 STALL 时必须把当前 `OPRDY` 一起写回，否则丢包。
- **端点中断使能寄存器不随总线复位恢复**：复位处理里要重写 `INTRIN1E/INTROUT1E`。
- **不要依赖 XISEG 静态初始化**：SDCC 把带非零初值的 xdata 变量放 XISEG，启动复制
  在 STC8H 上不可靠（0xA5 哨兵读回 0xC5）；**所有需要非零初值的静态/全局变量都在
  初始化函数里运行时赋值**（端点表/接口对象等）；可用 `.map` 的 XISEG 大小检查
  （当前应为 0）。若 XISEG 初始化失效，端点回调会登记到 EP0 槽位，导致所有 bulk
  端点假死。
- **SDCC 中断向量声明**：向量跳转只在含 `main()` 的 TU 生成，且该 TU 必须看到带
  `__interrupt` 的**声明**；`stc_usb_dev.h` 用 `STC_ISR(usb_dev_irq, USB_VECTOR);`
  声明、定义在 `.c` 里，`main.c`/`main_lite.c` 只要 include 该头，不要再写一遍
  （否则 error 71）。
- **主频与 USB 时钟独立**：USB 用内部 IRC48M（`IRC48MCR`），CPU/IRC 由 STC-ISP 的
  IRC 选项决定；改 CPU 主频不影响 USB 枚举，但影响 CDC 波特率/延时/SWD 时序。
- **EAXFR**：`P_SW2 |= 0x80` 后才能访问扩展 SFR（IRC48MCR 等）；`usb_dev_init()`
  内部已置位，`main()` 开头也置位。
- **STC8H 端口特性**：端口读返回引脚电平、写写锁存；准双向读引脚需锁存=1；SWDIO
  释放前锁存必须为 1（见 §6.1）。

### 8.5 并发模型

- **完整镜像（`--stack-auto`）**：主循环与 USB ISR 共享的函数必须有软栈；ISR 只做
  EP0/总线事件/清标志，数据端点由主循环轮询；主循环执行长 DAP 命令时通过
  `usb_dev_irq_suspend()/resume()` 临时关 `IE2.7(EUSB)`（保留 EA 和 UART2 中断）；
  USB 端点 API 内部再用 `usb_lock()` 关 USB 中断，支持嵌套重入。UART2 ISR 与 USB
  ISR 同级、不嵌套，栈深度有意控制。
- **lite 镜像（无 `--stack-auto`）**：`main_lite.c` 处理命令期间
  `usb_dev_irq_suspend()/resume()` + USB 栈锁 + 无 UART2 ISR，避免共享变量撕裂。
- **队列索引/计数用 `uint8_t`**：8051 的 16 位读改写不是原子的；`DAP_PACKET_COUNT=4`
  时 8 位回绕比较足够；USB 中断写索引、主循环读索引不会撕裂。
- **CDC 与 SWD**：UART2 中断会随机抢占主循环/SWD 快路径（见 §6.3/§7）；CDC 回环
  数据不丢，但 3M SWD 吞吐在 CDC 活跃时会下降。

---

## 9. 验证状态

### 9.1 构建产物（当前构建）

- `make`：2 个目标全部通过；`stc-link` 31,016 B（47.3%，上限 64 KiB，hex 74,799 B）、
  `stc-link-lite` 12,204 B（**99.3%**，上限 **12 KiB**，hex 29,436 B）。
  链接选项分别为 `--code-size 65536` / `--code-size 12288`。
- 干净重建与当前产物 SHA256 完全一致：`stc-link` `F935FC74…DA50C`、
  `stc-link-lite` `07183F02…1C83`。
- 资源占用：完整镜像 31,016 B Flash / 1,079 B XRAM / 223 B 栈；
  lite 12,204 B / 400 B / 165 B。

### 9.2 实板验证（完整镜像，2026-12-15；fosc = IRC = 45.1584 MHz）

- 探针识别：`pyocd list` → `STC-Link CMSIS-DAP` / `F784C9E40A0BCA`；`DAP_Info`
  vendor `STC-Link`、product `CMSIS-DAP`、FW 2.1.1、caps 0x11、包数 4×64；
- 调试会话：CPUID `0x410FC241`、halt；RAM 单字写读 PASS；16 KiB 块写读
  **写 100.8 / 读 102.1 KiB/s**（38.8/38.3 µs/字，`verify_dap_hw.py --freq 3000000`）；
- `tools/bench_dap.py --size 16384 --freqs 1M,2M,3M --latency`：

  | SWCLK 请求 | 写 KiB/s | 读 KiB/s | 写 µs/字 | 读 µs/字 |
  | --- | --- | --- | --- | --- |
  | 1 MHz | 51.3 | 48.0 | 76.1 | 81.3 |
  | 2 MHz | 69.2 | 64.3 | 56.4 | 60.7 |
  | 3 MHz | **98.5** | **102.5** | **39.6** | **38.1** |

  单次往返（写/读）：1M 118/461 µs、2M 90/399 µs、3M 71/354 µs。
- 复位 A（`DAP_SWJ_Pins` nRESET）：DHCSR `0x00030003` → `0x03010001`；复位 B
  （`DAP_ResetTarget`）：应答 `0a 00 01`，DHCSR `0x01030003` → `0x03010001`；均 PASS；
  说明 3M 快路径下的单字/软复位路径也正常。
- **SWCLK 波形（SLogic16 U3 @10 MS/s，D0=SWCLK；D1 未接入）**：每个完整字的
  SWCLK burst 都是 **48 个连续 clocks**；98 个 burst 中 95 个正好 48 clocks
  （3 个是相邻两字间隔小于分组阈值的合并），48-clock burst 跨度 **158–159 个采样点
  = 15.8–15.9 µs**，与 48×15 clocks 一致；没有缺拍/多拍。同一抓取里小间隔约
  23 µs/字，即命令层/USB 仍是主要剩余开销。

### 9.3 CDC 验证（2026-12-15，P1.0–P1.1 短接）

- `verify_dap_hw.py --size 16384 --freq 3000000`：**CDC 回环 9 种长度
  （1/8/32/63/64/65/128/200/256 B）@115200 全对**；同轮核心检查（识别、CPUID、
  RAM、复位 A/B）全部 PASS，退出码 0。
- 1 KiB 回环绝对时序（pyserial，P1.0–P1.1 短接）：
  @9600 1072.4 ms、@115200 89.8 ms、@230400 45.3 ms、@460800 22.5 ms；全部
  1024/1024 字节正确，与 45.1584 MHz 理论时序一致（约 +0.5%～+1.9%）。
- **并发测试**：3M SWD 16 KiB bench 与 CDC @230400 1 KiB 回环同时运行：
  CDC 87/87 轮全对（0 错误）；SWD 吞吐降为 **75.8 / 79.0 KiB/s**（空闲时
  98.5/102.5）。说明 CDC 功能与 DAP 可并发工作，但 UART2 中断会抢占 SWD 并拉低
  3M 吞吐/均匀性（见 §6.3、§10.1）。

### 9.4 仍待完成

- Keil (MDK) 客户端复位（探针侧两条复位路径已实板 PASS；本构建机未安装 Keil）；
- lite 镜像硬件验证（P3.3 SWDIO、nRESET-only 复位、12 KiB 稳定性；尺寸验收已完成：
  12,204 B / 12,288 B = 99.3%）；
- 两镜像 IRAM 栈最坏深度（完整 223 B / lite 165 B 余量）；
- OpenOCD / 200 轮稳定性本轮未复测；
- 3M 档的 `SWJ_Sequence` / `SWD_Sequence`（line reset、TARGETSEL）仍走慢路径；
- 并发 CDC 活跃时的 3M 波形均匀性（当前 UART2 中断会引入抖动；若要在 CDC 活跃时
  严格均匀，需在快路径期间屏蔽 UART2 中断并评估高波特率丢字节风险）。

---

## 10. 已知限制与常见问题

### 10.1 已知限制

- **3 MHz 快路径只在完整镜像**：`stc-link` 在主机请求 >=3 MHz 时走 `swd_fast.c` 的
  15-clock/bit 汇编路径；lite 不编快路径（12 KiB 预算只剩 84 B），仍保持 2 MHz 上限与
  原 C 慢路径。
- **3 MHz 快路径的适用范围**：只覆盖 `SWD_Transfer`（SWD 事务）；`SWJ_Sequence` /
  `SWD_Sequence`（line reset、TARGETSEL）仍走慢路径；`DAP_SWD_Configure` 把
  turnaround 设为 1 以外的值时自动回退慢路径（仍正确，只是慢）。3 MHz 档下
  `idle_cycles`（pyOCD 默认 2）也按 15-clock/bit 打，整字共 48 clocks。
- **SWD 吞吐剩余瓶颈在命令层/USB**：3M 时 48 clocks/字 ≈ 15.9 µs 的 SWCLK 只占每字
  ~39.6 µs 的一部分；其余是 DAP block 循环、`SWD_Transfer` 适配与 USB 往返。当前实现
  已把 block 命令改成 `__xdata` 指针 + 字节缓冲，继续优化需要重写命令层循环。
- **CDC 并发影响 3M**：UART2 中断与主循环 CDC 搬运会抢占 SWD；230400 回环并发时
  SWD 吞吐为 75.8/79.0 KiB/s（空闲时 98.5/102.5 KiB/s），且 SWCLK 波形会被中断拉长。
  数据不丢、复位正常；要严格均匀的 3M 波形应保持 CDC 空闲。
- **lite 镜像尚未上机**：SWDIO 需改接 **P3.3**；12 KiB 预算只剩 84 B；没有 CDC，
  `DAP_ResetTarget` 只拉 nRESET 脉冲（无 SYSRESETREQ），Keil 软复位路径不适用。
- **Keil (MDK) 客户端复位尚未由用户确认**：探针侧 `DAP_SWJ_Pins` / `DAP_ResetTarget`
  两条复位路径已实板 PASS（本构建机未安装 Keil，客户端需在有 Keil 的机器上确认）。
- **IRAM 栈最坏深度未实测**：完整镜像 223 B / lite 165 B 余量；深调用链仍是风险点。
- **OpenOCD / 200 轮稳定性本轮未复测**：本轮改动集中在 SWD 物理层/快路径与
  DAP block 搬运，USB 设备栈与 CDC 未改。
- **不支持 SWO / JTAG / CMSIS-DAP UART 命令**：两个镜像都只做 SWD；CDC 串口走独立
  CDC 接口，只支持 8N1；高波特率下 UART2 中断与 USB 同级、不嵌套，理论上可能丢字节。
- **序列号 = 纯芯片唯一 ID**：CHIPID 前 7 字节的 14 位十六进制串，读不到时回落
  `STC8H8K64U`；pyOCD 的 `Board ID … is not recognized` 仅为提示。
- **主频必须一致**：STC-ISP 的 IRC 与 `FOSC`（默认 45.1584 MHz）不一致时，CDC
  波特率/SWD 延时都会按错误主频换算（USB 本身用独立的 IRC48M）；**必须选 45.1584 MHz**。
- **`stc8h-template/` 仅参考**：不参与任何构建；内部内容（包括旧构建文件与
  `STC8H.pdf`）保持原样。
- **文档合并**：原先分散在 `docs/*.md` 与 `src/README.md` 的内容已并入本文档；
  SDCC/Keil 移植规范见 §11。

### 10.2 常见问题 / 故障排查

| 现象 | 排查 |
| --- | --- |
| 设备不枚举 / 代码 10/28 | 确认 STC-ISP 的 IRC 与 `FOSC` 一致（默认 45.1584 MHz）并勾选「复位脚用作 I/O 口」；换 USB 口/线；在设备管理器查看 PnP 状态并清理旧设备节点 |
| pyOCD 认不出探针 | `pyocd list --probes` 应显示 `STC-Link CMSIS-DAP`；产品串必须含 `CMSIS-DAP`；确认烧的是两个 DAP 镜像之一 |
| 目标无响应 | 检查 SWDIO 接线：全功能 P3.4 / **lite P3.3**；降低 `adapter speed`；共地、目标供电；确认 NRESET 释放 |
| 复位无效 | 全功能镜像先确认目标支持 SYSRESETREQ 且 SWD 已连接；lite 只能靠 nRESET 线；确认 P5.4 选项 |
| 串口打不开 | 只有全功能镜像有 CDC；检查设备管理器 `STC-Link CDC` 与 usbser 绑定；P1.0/P1.1 是否接对 |
| 串口回环失败 | 确认 **P1.0–P1.1 已短接**、115200 8N1、流控关闭；`verify_dap_hw.py` 的 CDC 项需短接才 PASS |
| 换主频后波特率/延时不对 | STC-ISP 的 IRC 必须与 `FOSC`（默认 45.1584 MHz）完全一致 |
| 3M 档速度与 2M 一样 | 确认烧的是完整镜像 `stc-link`、主机确实发了 >=3 MHz 的 `DAP_SWJ_Clock`、`DAP_SWD_Configure` 的 turnaround=1；`SWJ_Sequence`/`SWD_Sequence` 仍走慢路径（line reset 不计入吞吐）；lite 不编快路径 |
| 3M 波形占空比/均匀性 | 3M 快路径固定 15 clocks/bit（低 8 / 高 7），请求/ACK/数据/奇偶/idle 全部同模板；见 §6.3 与 §9.2 的 SLogic16 抓取（每字 48 连续 clocks） |
| 并发 CDC 时 3M 变慢 | 正常现象：UART2 中断与 CDC 搬运抢占 SWD；见 §6.3、§9.3；需要严格均匀时保持 CDC 空闲 |
| 重烧固件时 STC-ISP 找不到 `(HID1) USB-Writer` | STC8H USB-ISP 需要冷启动时 P3.2 拉低（本固件未实现 `@STCISP#`/`IAP_CONTR=0x60`）；短接 P3.2 再上电，或只重新插拔 USB 会回到用户固件 |
| 重新插拔后探针不再响应 | 先确认是否在做 USB-ISP/热复位实验；STC8H 的 USB 用户程序热复位不会自动重枚举，需断电重上电（必要时 P3.2 拉低进 ISP 重新烧录） |
| 找不到 `cc1` / SDCC 报错 | 见 §3.5 / §3.10 |
| 改了代码但产物没更新 | 用 `make <目标>` 增量构建；异常时 `make clean` 后重新 `make` |

---

## 11. SDCC 移植规范

> 本节保留 Keil C51 → SDCC/C11 的通用移植规范（当前工程仍遵循其原则）；
> `tools/` 只保留面向使用者的测试脚本。

**语言与类型**：选 **C11**（`--std=c11`；SDCC 4.6 的 C23 支持不完整，`constexpr`、
`enum : uint8_t` 报错；C11 的 `stdint`/`stdbool`/`_Static_assert`/匿名联合/
`restrict`/`static inline` 可用）。厂商 `u8/u16/u32`、`int8/...` 统一改用
`<stdint.h>`；`#define NULL 0` 删除，用 `<stddef.h>` 的标准 `NULL`；
`TRUE/FALSE/ENABLE/DISABLE/SUCCESS/FAIL` 等语义宏保留在 `defs.h`。

**存储空间关键字**：

| 厂商（Keil） | 本工程（SDCC） |
| --- | --- |
| `xdata` | `__xdata` |
| `code` | `__code`（常与 `const` 连用：`static const uint8_t __code tab[]`） |
| `data` | `__data` |
| `idata` | `__idata` |
| `pdata` | `__pdata` |
| `bit` / `sbit` | `__bit` / `__sbit` |
| `sfr` / `sfr16` | `__sfr` / `__sfr16` |
| `reentrant` | `__reentrant` |

注意：`__bit` 变量只能是全局或静态变量，SDCC 不支持局部 `__bit`。

**中断服务函数**：用 `STC_ISR(name, vec)`（见 `compiler.h`）替代 Keil 的
`interrupt N`；SDCC 依据 `__interrupt(n)` 自动生成 `0x0003 + 8n` 向量跳转，
厂商 `isr.asm` 向量表不再需要。

> ⚠ **关键规则：ISR 原型必须出现在含 `main()` 的源文件里**。SDCC 只在包含 `main()`
> 的编译单元看到 ISR 原型时才生成该模块的中断向量跳转；ISR 定义在别的 `.c` 而
> `main.c` 没声明时，编译链接都成功但向量表为空、中断永远不触发。因此
> `main.c` 里写 `STC_ISR(uart2_isr, UART2_VECTOR);` 等原型声明。

高号中断（RTC=36、DMA ADC=48、GPIO=37…）厂商用 `isr.asm` 转发到 13 号；SDCC 可直接
使用真实中断号，本工程按真实向量声明（如需要可扩展）。

**内联汇编与内建函数**：`_nop_()` → `STC_NOP()`（`__asm NOP __endasm`）；
`_testbit_(x)` 需人工改写为 `if (x) { x = 0; ... }` 等价形式；`<intrins.h>` 不再需要。

**代码风格**：函数原型写 `(void)`；仅本文件使用的函数/变量加 `static`，只读参数加
`const`；寄存器/常量宏保持厂商命名；保留厂商原有中文说明/版本信息与 TODO 占位；
逗号表达式语句拆成独立语句；一行 `#define` 便捷宏保持原样。

**验收标准**：全量构建无 error；每个目标产出 `.hex` 且 RAM/Flash 合理；无 warning
（SDCC 没有 gcc 的 `-Wall`；`-W` 是透传给汇编器/链接器的，个别噪音告警用
`--disable-warning <编号>` 关闭，本工程关闭 110）；不允许"功能相近但不同"的改动。

**移植兼容性修正记录**：

| 位置 | 问题 | 修正 |
| --- | --- | --- |
| `STC8G_H_NVIC.c` | `Priority = NULL;` 依赖厂商 `#define NULL 0`，改用 `<stddef.h>` 后类型不符 | 改为 `STC_UNUSED(Priority);` |
| `STC8G_H_Soft_I2C.c` | `dat <<= 1;` 前 `dat` 未初始化 | 改为 `uint8_t i, dat = 0;`（结果等价） |
| `STC8G_H_UART.c` | `char putchar(char c)` 与 SDCC `<stdio.h>` 的 `int putchar(int)` 冲突 | 改为 `int putchar(int c)` |
| `STC8G_H_Exti.c` | 末尾 `return FAIL;` 不可达（SDCC warning 126） | 删除不可达语句并注释 |
| `STC8G_H_SPI.c` | `__bit B_SPI_Busy` 未声明 `volatile`，SDCC 把忙等优化成常量循环 | 改为 `volatile __bit` |
| `STC8G_PWM15bit.c` | 寄存器地址表未加 `const`；地址转指针用了通用指针（error 47） | 表加 `static const`；指针改为 `volatile uint8_t/uint16_t __xdata *` 并显式转换 |
| `STC8G_H_SPI.h` / `_Isr.c` | `SPSTAT = SPIF + WCOL;`（`+` 产生 int）触发 warning 158 | 加 `(uint8_t)` 显式转换 |
| `STC8G_H_EEPROM.h` / `STC8H_RTC.c` | `1<<7`、`0x80 + 0x40` 等 int 表达式赋给 SFR | 改为等值常量 `0x80` / `0xC0` |

结构性调整：厂商 NOP 宏表改写为 `STC_NOP()` 并用 `do{}while(0)` 包成语句；不移植
`isr.asm`；PCA 的 `NVIC_PCA_Init()` 合并进规范驱动库；个别示例用 `model="large"`
解决 `printf`/驱动占用内部 RAM 的问题。

**SDCC 与 Keil 已知行为差异**：SDCC 默认参数放寄存器/内部 RAM（类似 Keil small），
深调用注意栈；`printf` 浮点需额外链接选项；`__bit` 只能全局/静态；SDCC 自动保护 ISR
使用的寄存器，不用 `using n` 寄存器组切换；`__xdata` 指针为 16 位（DPTR）；SDCC
不保证与 Keil 相同的最坏执行时间，依赖精确时序的代码必须上机复测（3M SWD 快路径
即按 STC8H 实测周期表逐条核算并实板验证）。

---

## 12. 参考

- ARM CMSIS-DAP 规范：<https://arm-software.github.io/CMSIS_5/DAP/html/index.html>
- STC8H8K64U 技术手册（仓库参考件 `stc8h-template/STC8H.pdf`）：指令周期表
  （§13.2，p1023-1026）、USB 设备控制器、复位/USB-ISP、RSTFLAG、I/O 与看门狗。
- 本仓库源码：`src/swd_fast.c`（3M 汇编快路径）、`src/swd_phys.c`（慢路径/适配）、
  `src/DAP.c`（DAP 命令层）、`src/stc_usb_dev.c`（USB 设备栈）、
  `src/cdc_bridge.c`（CDC 桥）。
