# stc-link —— STC8H8K64U DAP v2 (bulk) 调试器固件

基于 STC8H8K64U（8051 核，SDCC 4.6 / mcs51）的 USB 调试探针固件。USB 设备控制器由
本工程的单文件设备栈直接驱动（`stc_usb_dev.c`，无移植层 / 无 OSAL / 无函数指针回调），
DAP 命令层在 `DAP.c`，SWD 位操作在 `swd_phys.c`。

本目录构建 **2 个镜像**：

| 目标 | 形态 | 端点 | 命令层 | 用途 |
| --- | --- | --- | --- | --- |
| `stc-link` | DAP v2 bulk + CDC ACM 复合：3 接口 / 5 端点，98B 配置，`EF/02/01` + IAD，MS OS 2.0 | EP1 OUT / EP2 IN（64B）+ EP3 IN(16B) / EP4 OUT / EP5 IN | `DAP.c`（DAP 2.1.1） | SWD 调试 + 一路虚拟串口桥到目标 UART2 |
| `stc-link-lite` | DAP-only：2 接口 + IAD，49B 配置，MS OS 2.0 | EP1 OUT / EP2 IN（64B） | `main_lite.c`（DAP 2.1.0 SWD 子集已合并） | 只要 SWD 调试的场合；Flash 预算 12 KiB，SWDIO 改到 P3.3 |

| 目标 | Flash | XRAM | IRAM 栈余量 | hex |
| --- | --- | --- | --- | --- |
| `stc-link` | **29,773 B（45.4%）** | 1,079 B | 223 B | `build/stc-link.hex`（71,806 B） |
| `stc-link-lite` | **12,204 B（18.6%）** | 400 B | 165 B | `build/stc-link-lite.hex`（29,436 B） |

- `stc-link` SHA256：`680F81B8051B71B84AF99C68A6135D5B8FA5D5E3488072EE83EF8E9CF2890660`
- `stc-link-lite` SHA256：`07183F02DA5EA557A171D38946A0705052D3E0C14828DD9881BB3EDE529F1C83`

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
├── swd_phys.c/.h    SWD 位翻转物理层 + 命令层适配与目标软复位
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
4. 冷启动进 ISP 下载，完成后重新上电。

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
- SWCLK 请求上限 2 MHz；实际速度受 8051 位操作开销限制（详见 `swd_phys.c` 注释）。

## 串口（仅全功能镜像）

- 默认 115200 8N1；主机改 line coding 会同步改 UART2 波特率（UART2 硬件固定 8N1）；
- 接线（3.3V TTL，必须共地）：`STC P1.0 (RxD2) ← 目标 TX`、`STC P1.1 (TxD2) → 目标 RX`、`GND ↔ GND`；
- `DTR` / `RTS` 分别跟随 P3.5 / P3.3（低有效），可给目标板做复位/BOOT 控制；
  **lite 的 P3.3 是 SWDIO，不能当 RTS 用**；
- 自检：P1.1 与 P1.0 短接，115200 8N1、关闭流控后做回环测试。

## 硬件验证（合并版，2026-12-13，IRC=45.1584MHz）

- 识别：`pyocd list` → `STC-Link CMSIS-DAP` / `F784C9E40A0BCA`；`DAP_Info` vendor
  `STC-Link`、product `CMSIS-DAP`、FW 2.1.1、caps 0x11、包数 4×64；CDC 口 `COM21`；
- pyOCD：CPUID `0x410FC241`、halt；RAM 单字 PASS；16 KiB 块 **写 46.4 / 读 44.4
  KiB/s**（84.2/87.9 µs/字）；
- `tools/bench_dap.py`（16 KiB 块、64B 包）：1 MHz 写 46.0 / 读 44.7 KiB/s
  （84.9/87.3 µs/字）；**2 MHz 写 59.9 / 读 58.5 KiB/s**（65.3/66.7 µs/字）；
- 复位 A（`DAP_SWJ_Pins` nRESET）DHCSR `0x00030003`→`0x03010001`；复位 B
  （`DAP_ResetTarget`）应答 `0a 00 01`，DHCSR `0x01030003`→`0x03010001`；均 PASS；
- OpenOCD 0.12：`Using CMSIS-DAPv2 ... serial=F784C9E40A0BCA`、`SWD supported`、
  `Atomic commands supported`、`FW Version 2.1.1`、`Interface ready`、
  `clock speed 2000 kHz`；
- CDC 回环：9 种长度（1/8/32/63/64/65/128/200/256 B）全对；1 KiB 绝对时序 @9600
  1072.8 ms / @115200 89.8 ms / @230400 45.3 ms（ratio 1.006/1.010/1.019）
  → 实板 IRC = 45.1584MHz；
- 稳定性：pyOCD 200 轮 16 KiB RAM 块写读 **200/200、0 错误**（6.25 ms/轮）。

> **STC-ISP 的 IRC 必须选 45.1584MHz**（与 Makefile `FOSC` 一致）。曾用 IRC=24MHz
> 误配测试：功能仍全部 PASS，但 bench 约 24.5/23.8 KiB/s（1 MHz）、CDC 1 KiB
> @115200 约 168.5 ms。lite 镜像尚未做硬件验证。

## 已知限制

1. 不支持 SWO / JTAG / DAP UART 命令：`SWO_*=0`、`DAP_JTAG=0`、`DAP_UART=0`
   （串口走独立 CDC 接口）；
2. CDC 只支持 8N1（仅全功能镜像）；高波特率下 UART2 中断与 USB 同级、不嵌套，
   理论上可能丢字节；
3. lite 镜像 Flash 预算 12 KiB（当前 12,204 B，余量 84 B）；加功能前先确认余量；
   lite 也尚未做硬件验证（SWDIO=P3.3、nRESET-only 复位）；
4. lite 不链接完整命令层，也没有 CDC 与目标软复位；
5. Keil (MDK) 客户端复位尚未由用户确认（探针侧两条复位路径已实板 PASS）。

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
- 构建后依次跑根目录的 `tools/build_report.ps1`、`tools/check_vectors.py`、
  `tools/check_cherrydap_image.py`；上机再用 `tools/verify_dap_hw.py`。
