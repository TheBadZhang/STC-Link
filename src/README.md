# stc-link —— STC8H8K64U DAP v2 (bulk) 调试器固件

基于 STC8H8K64U（8051 核，SDCC 4.6 / mcs51）的 USB 调试探针固件。USB 设备控制器由
本工程的单文件设备栈直接驱动（`stc_usb_dev.c`，无移植层 / 无 OSAL / 无函数指针回调），
DAP 命令层在 `DAP.c`，SWD 位操作在 `swd_phys.c`（1M/2M 慢路径）与 `swd_fast.c`
（完整镜像 3M 汇编快路径）。

本目录构建 **2 个镜像**：

| 目标 | 形态 | 端点 | 命令层 | 用途 |
| --- | --- | --- | --- | --- |
| `stc-link` | DAP v2 bulk + CDC ACM 复合：3 接口 / 5 端点，98B 配置，`EF/02/01` + IAD，MS OS 2.0 | EP1 OUT / EP2 IN（64B）+ EP3 IN(16B) / EP4 OUT / EP5 IN | `DAP.c`（DAP 2.1.1） | SWD 调试 + 一路虚拟串口桥到目标 UART2；含 3M 快路径 |
| `stc-link-lite` | DAP-only：2 接口 + IAD，49B 配置，MS OS 2.0 | EP1 OUT / EP2 IN（64B） | `main_lite.c`（DAP 2.1.0 SWD 子集已合并） | 只要 SWD 调试的场合；Flash 预算 12 KiB，SWDIO 改到 P3.3；不编快路径 |

| 目标 | Flash | XRAM | IRAM 栈余量 | hex |
| --- | --- | --- | --- | --- |
| `stc-link` | **31,016 B（47.3%）** | 1,079 B | 223 B | `build/stc-link.hex`（74,799 B） |
| `stc-link-lite` | **12,204 B（18.6%）** | 400 B | 165 B | `build/stc-link-lite.hex`（29,436 B） |

- `stc-link` SHA256：`F935FC7497A201A11ED93BC82891A6ACD7359D96177A8E097F88C7CB606DA50C`
- `stc-link-lite` SHA256：`07183F02DA5EA557A171D38946A0705052D3E0C14828DD9881BB3EDE529F1C83`
  （与加 3M 快路径前逐字节相同）

两个镜像共用同一套设备栈、描述符（`usb_desc.c` 的 `DAP_VARIANT_CDC` 分支）、板级
代码与 SWD 物理层；差异由 Makefile 的 `-D` 宏（`DAP_LITE` / `DAP_VARIANT_CDC`）和
源文件列表/编译选项分开。

## 目录结构

扁平布局（无子目录，构建 include 只有 `-Istc-link`）：

```
src/
├── README.md
├── main.c           全功能镜像：启动顺序/主循环/看门狗/UART2 向量/DAP 队列与轮询/LED
├── main_lite.c      lite 镜像：启动顺序/单包主循环/IRQ suspend/STALL 桩 + DAP 命令层
├── DAP.c/.h         CherryDAP 命令层（仅全功能镜像）
├── DAP_config.h     命令层配置：引脚、时钟、包长、DAP_Info 串
├── cdc_bridge.c/.h  CDC ACM <-> UART2 桥（仅全功能镜像）
├── usb_desc.c/.h    设备/配置/字符串/BOS/MS OS 2.0 描述符 + 端点表
│                    （全功能镜像的 usb_app_class_setup 也在 usb_desc.c 末尾）
├── usb_ident.h      USB 对外身份串（描述符与 DAP_Info 共用）
├── stc_usb_dev.c/.h STC8H8K64U 专用 USB 设备栈
├── board.c/.h       板级初始化、LED、NRESET、DTR/RTS、毫秒延时、芯片唯一 ID
├── swd_phys.c/.h    SWD C 位翻转慢路径（1M/2M）+ 命令层适配与目标软复位
├── swd_fast.c/.h    3 MHz SWD 汇编快路径（仅完整镜像；15-clock/bit、48 clocks/字）
├── config.h         主频等全局配置
├── stc8h.h          SDCC 版 SFR/位定义
├── compiler.h       编译器抽象（STC_ISR / STC_NOP / 存储空间）
├── defs.h           语义宏（SUCCESS/ENABLE/...）
└── sdcc_compat.h    CherryDAP 源码的 SDCC 兼容层
```

> 已合并/删除的文件：`usb_app_hooks.c` 合并进 `usb_desc.c`；`dap_main.c/.h` 合并进
> `main.c`；`dap_min.c/.h` 合并进 `main_lite.c`；`usb_compat.h` 删除（统一 include
> `usb_desc.h`）。构建规则在仓库根 `Makefile`（本目录不含 Makefile）。

## 构建

依赖：SDCC 4.6（mcs51）、GNU make（Windows 可用 MinGW 的 `make`/`mingw32-make`）。
**推荐用仓库根目录的 `build.ps1`**（自动定位 SDCC、设置 `SDCC_BIN`/PATH、调用 make）：

```powershell
# 仓库根目录
pwsh -File build.ps1
pwsh -File build.ps1 -Clean
pwsh -File build.ps1 -SdccBin "C:/path/to/sdcc/bin" -Fosc 45158400 -Jobs 8
```

也可以手动设置 `SDCC_BIN` 后直接 make：

```powershell
$env:SDCC_BIN = "C:/path/to/sdcc/bin"
make                  # 两个镜像
make stc-link         # 只构建完整镜像
make stc-link-lite    # 只构建精简镜像
make clean            # 删除 build/
make FOSC=45158400    # 覆盖主频
```

产物在仓库根 `build/`：`stc-link.hex` / `stc-link-lite.hex`（Intel HEX，STC-ISP 直接
可用），同目录的 `.mem` / `.map` / `.lk` 可用于核对 Flash/RAM 占用与符号；中间 `.rel`
在 `build/obj/`。主频由 Makefile 变量 `FOSC` 给出（默认 `45158400`），构建时写入
`MAIN_Fosc`，必须与 STC-ISP 下载时选择的 IRC 完全一致。

## 烧录（STC-ISP）

1. 芯片选 `STC8H8K64U`，打开对应 `.hex`；
2. 硬件选项：**IRC 频率必须等于 `FOSC`**（默认 45.1584MHz；两者不一致时
   CDC 波特率、延时和 SWD 时序都会按错误主频换算）。USB 时钟由内部 IRC48M
   独立提供，不受该选项影响；
3. 勾选「复位脚用作 I/O 口」（P5.4 出厂是 RST，不勾选则 NRESET 不受控）；
4. **进 USB-ISP**：STC8H8K64U 需要冷启动时把 **P3.2（=SWCLK）拉低**（短接到 GND），
   再给探针上电/插 USB，约 1 秒后松开；STC-ISP 出现 `(HID1) USB-Writer` 后选择它并
   点「下载/编程」，完成后探针会重新枚举为 CMSIS-DAP。本固件没有实现
   `@STCISP#` / `IAP_CONTR=0x60` 不停电下载，**只重新插拔 USB 会直接回到用户固件**；
   热复位/看门狗复位在 USB 用户程序下不会自动重枚举（需要冷启动）。

## 引脚

| 引脚 | 功能 | 镜像 | 说明 |
| --- | --- | --- | --- |
| P3.2 | SWCLK | 两个 | 推挽输出，空闲高 |
| P3.4 | SWDIO | 全功能 | 推挽输出 / 准双向输入动态切换 |
| P3.3 | SWDIO | **仅 lite** | lite 无 CDC，与全功能镜像的 RTS 是同一引脚（不会同时使用） |
| P5.4 | NRESET | 两个 | 准双向（等效开漏 + 弱上拉），高 = 释放 |
| P3.6 | LED_DAP | 两个 | 低电平点亮，由 `DAP_HostStatus(CONNECTED)` 控制 |
| P3.7 | LED_UART | 全功能 | UART2 活动指示 |
| P1.0 / P1.1 | RxD2 / TxD2 | 全功能 | CDC 串口桥（目标 UART2） |
| P3.5 / P3.3 | DTR / RTS | 全功能 | CDC 流控，低有效；lite 的 P3.3 是 SWDIO |
| P3.0 / P3.1 | USB D-/D+ | 两个 | 由 USB 外设接管 |

## USB 身份与主机识别

- **VID:PID = 0D28:0204**，bcdUSB 0x0210，bDeviceClass = `EF/02/01` + IAD（组合设备）；
- 产品串 / 接口串是主机端识别探针所必需的固定名称，统一定义在 `usb_ident.h`，
  描述符与 `DAP_Info` 共用同一份，不要单独改；
- **序列号 = 芯片唯一 ID**：CHIPID 前 7 字节的 14 位十六进制（读不到时回落到
  `STC8H8K64U`）。USB iSerialNumber 与 `DAP_Info(0x03)` 同串，多台探针天然不冲突；
  同一芯片刷不同固件版本时序列号不变，Windows 可能复用旧设备节点 / MS OS 缓存
  （行为没变时用管理员权限删掉设备节点或换 USB 口即可）；
- 全功能镜像在设备管理器里出现两个功能节点（调试探针 + `STC-Link CDC` (COMx)），
  lite 只有调试探针一个。

## SWD / 复位

- 完整镜像支持两条复位路径：`DAP_ResetTarget`（先让目标执行 `SYSRESETREQ`，再拉低
  nRESET 20ms 后释放）与 `DAP_SWJ_Pins` 拉 nRESET；lite 只有 nRESET 脉冲；
- 目标板必须接 nRESET（P5.4），否则复位功能依赖目标自身电路；
- **3 MHz 汇编快路径（仅完整镜像）**：主机 `DAP_SWJ_Clock >= 3 MHz` 且 `turnaround==1`
  时走 `swd_fast.c`：15 clocks/bit（低 8 / 高 7），实际 **3.01056 MHz**，请求/ACK/
  数据/奇偶/idle 全部同一模板，整字 48 clocks（≈15.9 µs）；1M/2M 仍走 `swd_phys.c`
  的 C 慢路径（约 1.02 / 1.7 MHz）。lite 上限仍是 2 MHz（不编快路径）。
  `SWJ_Sequence`/`SWD_Sequence`、turnaround≠1 仍走慢路径；详见 `docs/DAP.md` §3.3。

## 串口（仅全功能镜像）

- 默认 115200 8N1；主机改 line coding 会同步改 UART2 波特率（UART2 硬件固定 8N1）；
- 接线（3.3V TTL，必须共地）：`STC P1.0 (RxD2) ← 目标 TX`、`STC P1.1 (TxD2) → 目标 RX`、`GND ↔ GND`；
- `DTR` / `RTS` 分别跟随 P3.5 / P3.3（低有效），可给目标板做复位/BOOT 控制；
  **lite 的 P3.3 是 SWDIO，不能当 RTS 用**；
- 自检：P1.1 与 P1.0 短接，115200 8N1、关闭流控后做回环测试。

## 硬件验证（合并版，2026-12-14 v2，IRC=45.1584MHz）

- 识别：`pyocd list` → `STC-Link CMSIS-DAP` / `F784C9E40A0BCA`；`DAP_Info` vendor
  `STC-Link`、product `CMSIS-DAP`、FW 2.1.1、caps 0x11、包数 4×64；
- pyOCD（`verify_dap_hw.py --freq 3000000`）：CPUID `0x410FC241`、halt；RAM 单字 PASS；
  16 KiB 块 **写 100.9 / 读 102.2 KiB/s**（38.7/38.2 µs/字）；
- `tools/bench_dap.py`（16 KiB 块、64B 包）：
  - 1 MHz：写 51.3 / 读 48.0 KiB/s；
  - 2 MHz：写 69.2 / 读 64.3 KiB/s；
  - **3 MHz：写 98.5 / 读 102.8 KiB/s**（39.6/38.0 µs/字）；旧固件 2M/3M 档均为
    59.9/58.5 KiB/s，**3M 档 +64% 写 / +76% 读**；
- 复位 A（`DAP_SWJ_Pins` nRESET）DHCSR `0x00030003`→`0x03010001`；复位 B
  （`DAP_ResetTarget`）应答 `0a 00 01`，DHCSR `0x01030003`→`0x03010001`；均 PASS；
- SLogic16（10 MS/s，D0=SWCLK）抓取：每个字 48 个连续 SWCLK，48-clock burst 跨度
  158–159 采样点 ≈15.8–15.9 µs，与 48×15 clocks 吻合；每个 burst 拍数一致，无缺拍；
- **本轮未复测**：OpenOCD、CDC 回环（`verify_dap_hw.py` 的 CDC 项因 P1.0–P1.1 未短接
  记 FAIL）、200 轮稳定性；USB/CDC 代码未改，2026-12-13 旧固件结果为：OpenOCD
  `Interface ready`/`clock speed 2000 kHz`、CDC 9 种长度全对、200/200 轮 0 错误。

> **STC-ISP 的 IRC 必须选 45.1584MHz**（与 Makefile `FOSC` 一致）。曾用 IRC=24MHz
> 误配测试：功能仍全部 PASS，但 bench 约 24.5/23.8 KiB/s（1 MHz）、CDC 1 KiB
> @115200 约 168.5 ms。lite 镜像尚未做硬件验证。

## 已知限制

1. 不支持 SWO / JTAG / DAP UART 命令：`SWO_*=0`、`DAP_JTAG=0`、`DAP_UART=0`
   （串口走独立 CDC 接口）；
2. CDC 只支持 8N1（仅全功能镜像）；高波特率下 UART2 中断与 USB 同级、不嵌套，
   理论上可能丢字节；
3. lite 镜像 Flash 预算 12 KiB（当前 12,204 B，余量 84 B）；加功能前先确认余量；
   lite 不编 3M 快路径，也尚未做硬件验证（SWDIO=P3.3、nRESET-only 复位）；
4. lite 不链接完整命令层，也没有 CDC 与目标软复位；
5. Keil (MDK) 客户端复位尚未由用户确认（探针侧两条复位路径已实板 PASS）；
6. 3 MHz 快路径仅覆盖 `SWD_Transfer`；`SWJ_Sequence`/`SWD_Sequence`、turnaround≠1
   仍走 C 慢路径；3M 档每字 48 clocks ≈15.9 µs，实测 39.6 µs/字，剩余时间在
   DAP block 循环、`SWD_Transfer` 适配与 USB 往返；
7. 未实现 `@STCISP#` / `IAP_CONTR=0x60` 不停电下载：重烧探针固件需 P3.2 拉低冷启动
   进入 USB-ISP（见「烧录」）。

## 维护要点（改代码前先读）

- **`main.c` 是完整镜像的 main + DAP 队列/轮询/LED**；精简镜像的对应逻辑在
  `main_lite.c`。Makefile 的 `FULL_SRCS` / `LITE_SRCS` 决定哪些 `.c` 参与编译。
- **`usb_desc.c` 同时包含完整镜像的类请求钩子 `usb_app_class_setup()`**
  （`#if DAP_VARIANT_CDC`）；lite 的 STALL 桩在 `main_lite.c`，不要重复定义。
- **USB 设备栈的并发前提**：完整镜像用 `--stack-auto`，主循环与 USB ISR 共享函数
  必须有软栈；lite 不开 `--stack-auto`，靠 `main_lite.c` 在处理命令期间
  `usb_dev_irq_suspend()/resume()` + 设备栈 `usb_lock()` + 无 UART2 ISR。
- **主频**：Makefile `FOSC` 同时写 `-DMAIN_Fosc=` 与链接宏；改 IRC 时必须同步。
- **栈余量**：完整镜像 223 B、lite 165 B；大局部数组一律放 `__xdata`。
- **3 MHz 快路径（`swd_fast.c`）维护**：
  - `__asm` 块里的注释**只写 ASCII**：SDCC 会把中文转成很长的 `\Uxxxxxxxx`，ASXXXX
    的注释行缓冲会溢出（实测 assembler 崩溃）；
  - 汇编里的 `.rept N` / `.macro` 结束符都是 **`.endm`**（不是 `.endr`；用 `.endr` 会
    静默吞掉后面的代码）；
  - 两个 asm 函数没有 C 局部变量、不碰 `_bp`/SP、直接 `ret`；不要往里加 C 变量
    （SDCC 不知道 inline asm 的 clobber，会把 C 变量留在 R 寄存器里）；
  - 指令条数就是时序：任何增删都要同步补 NOP，保持每拍 15 clocks（低 8 / 高 7）；
    改完用 `-S` 生成 asm，按 STC8H 指令表逐条核算并用列表模拟器核对；
  - `SWD_Transfer` 的 `data` 参数是 **`__data` 指针**（DAP.c/软复位的局部量都在内部
    RAM）；`DAP_SWD_TransferBlock` 的 request/response 假定在 **xdata**（USB 队列/
    ExecuteCommands 包内），若新增调用方传栈上缓冲需重新审视；
  - 快路径只由 `DAP_Data.fast_clock`（`swd_set_clock` 在 >=3MHz 时置位）+ turnaround==1
    触发；lite 不链接 `swd_fast.c`，改动 shared 代码时保证 lite hex 不变（本仓库用
    SHA256 对比）。
- 构建后依次跑根目录的 `tools/build_report.ps1`、`tools/check_vectors.py`、
  `tools/check_cherrydap_image.py`；上机再用 `tools/verify_dap_hw.py`。
