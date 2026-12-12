/*
 * STC-Link —— CMSIS-DAP 配置（STC8H8K64U）
 *
 * 本文件是命令层（dap/DAP.c）在 STC8H 上的**唯一**配置点：
 * DAP.c 只通过这里的宏与内联函数访问硬件。
 *
 * 使用范围：只有完整镜像 stc-link（DAP_VARIANT_CDC=1）用它；精简镜像
 * stc-link-lite 不链接完整命令层，命令层换成 main_lite.c 内置的 SWD 子集，因此
 * 不包含本文件（对外身份串走 usb_ident.h）。
 *
 * 引脚（与板级约定一致，详见 board.h）：
 *   P3.2 SWCLK     推挽输出
 *   P3.4 SWDIO     推挽输出 / 准双向输入 动态切换（完整镜像用 P3.4）
 *   P5.4 NRESET    准双向（等效开漏 + 弱上拉，高 = 释放）
 *   P3.6 LED_DAP
 *   P3.7 LED_UART  （CDC 目标用作串口活动灯）
 *
 * 三条硬约束（都是 SDCC 上踩过的坑，改之前先读）：
 *
 * 1. 第一行必须 include "sdcc_compat.h"（port/ 提供）：
 *    DAP.h / DAP.c 用 `__attribute__((weak))` 和
 *    `__Static_FORCEINLINE = __attribute__((always_inline)) static inline`，
 *    SDCC 对 __attribute__ 直接报 syntax error，必须先用兼容头把它抹成空。
 *
 * 2. 不要在这里重复定义 PIN_DELAY_SLOW / PIN_DELAY_FAST：它们由 DAP.h
 *    自己提供（DAP.c / SWD 物理层共用），本文件只能通过 DELAY_SLOW_CYCLES /
 *    DELAY_FAST_CYCLES 影响 DAP.c 里"请求频率 -> 循环次数"的换算。
 *
 * 3. SDCC 没有 weak 符号：DAP.c 里的 `__attribute__((weak)) void
 *    Set_Clock_Delay()` 抹掉属性后是**普通强符号**，所以 app 里绝不能写
 *    同名函数（会重复定义）。要改 SWD 时钟只能改下面的 DELAY_*_CYCLES。
 */

#ifndef __DAP_CONFIG_H__
#define __DAP_CONFIG_H__

#include "sdcc_compat.h"

#include <stdint.h>
#include <string.h>

#include "config.h" /* MAIN_Fosc + STC8H SFR（P32/P34/P54/P3M0/...） */
#include "board.h"  /* 引脚、PxM 掩码、LED */
#include "usb_ident.h" /* USB_STR_* —— 与 USB 字符串描述符共用同一份身份串 */

#ifndef __STATIC_INLINE
#define __STATIC_INLINE static inline
#endif

#ifndef __STATIC_FORCEINLINE
/* SDCC 没有 always_inline。这里退化成普通 static inline —— 注意 SDK 实测
 * SDCC 4.6 **不会**把它内联（汇编里仍是 call），所以真正每"位"调用一次的
 * 引脚操作用下面的宏实现，只有冷路径才用这个属性。 */
#define __STATIC_FORCEINLINE static inline
#endif

#ifndef __WEAK
#define __WEAK
#endif

/*==========================================================================
 * 1. 调试单元信息
 *========================================================================*/

/** 调试单元 CPU 时钟（Hz）。必须与 xmake 的 fosc / STC-ISP 里的 IRC 频率一致，
 *  否则 DAP_SWJ_Clock / DAP_Delay 换算出来的时间都是错的。 */
#define CPU_CLOCK               (MAIN_Fosc)

/** IO 端口写入的 CPU 周期数（8051 位寻址写 1~2 周期）。 */
#define IO_PORT_WRITE_CYCLES    2U

/** SWD 可用（JTAG 关闭：STC8H 板上没接 TDI/TDO/nTRST）。 */
#define DAP_SWD                 1
#define DAP_JTAG                0
#define DAP_JTAG_DEV_CNT        1U
#define DAP_CJTAG               0

/** DAP_Connect 默认端口 = SWD。 */
#define DAP_DEFAULT_PORT        1U

/** 默认 SWJ 时钟 1MHz（主机可再用 DAP_SWJ_Clock 覆盖）。
 *  实际 SWCLK 受 8051 位操作 + SDCC 函数调用开销限制会低于这个值。 */
#define DAP_DEFAULT_SWJ_CLOCK   1000000U

/** CMSIS-DAP v2 bulk 包大小（全速 USB 固定 64）。 */
#define DAP_PACKET_SIZE         64U

/** 请求/响应队列深度。4 组缓冲：2×4×64 = 512B XRAM，pyOCD 流水线够用；
 *  取 8 只是多 512B RAM，对吞吐几乎没帮助（8051 处理不过来）。 */
#define DAP_PACKET_COUNT        4U

/* ---- SWO：本板没接 SWO 引脚，全部关闭 ---- */
#define SWO_UART                0
#define SWO_UART_DRIVER         0
#define SWO_UART_MAX_BAUDRATE   0U
#define SWO_MANCHESTER          0
#define SWO_BUFFER_SIZE         0U
#define SWO_STREAM              0

/* ---- 时间戳：DAP 能力位上报 0（关闭） ----
 * 注意 SW_DP.c 的数据相位宏会**无条件**调用 TIMESTAMP_GET()，所以即使这里是 0
 * 也必须在文件末尾提供 TIMESTAMP_GET() 实现（见第 3 节）。 */
#define TIMESTAMP_CLOCK         0U

/* ---- CMSIS-DAP UART 命令通道：不用（串口走独立的 CDC ACM 接口） ---- */
#define DAP_UART                0
#define DAP_UART_DRIVER         0
#define DAP_UART_RX_BUFFER_SIZE 0U
#define DAP_UART_TX_BUFFER_SIZE 0U
#define DAP_UART_USB_COM_PORT   0

/* ---- 固定目标：无（不向主机上报固定的 Target 名称） ---- */
#define TARGET_FIXED            0

/** CMSIS-DAP 固件版本号（DAP_Info ID 0x04 返回）。
 *  与 USB 描述符 bcdDevice 无关；2.1.1 = 本命令层实现的 DAP 规范版本。 */
#define DAP_FW_VER              "2.1.1"

/*==========================================================================
 * 2. 字符串（DAP_Info 与 USB 字符串描述符共用，避免两处各写一份）
 *========================================================================*/

/* DAP_Info 的 vendor / product 字符串（与 USB 字符串描述符共用 usb_ident.h
 * 里的同一份定义，改一处两边都变）。
 *
 * pyOCD 的 `pyocd list` 里 "Probe/Board" 一列显示的是 "<vendor> <product>"，
 * 所以这里填 "STC-Link" + "CMSIS-DAP" 显示为 **STC-Link CMSIS-DAP**。
 *
 * product **必须包含 "CMSIS-DAP" 子串**：主机端调试器靠它（以及
 * VID/PID = 0D28:0204）识别这是 CMSIS-DAP 探针；改成别的名字会导致
 * 调试器找不到设备。制造商串只用于显示，不参与识别。
 *
 * USB iManufacturer/iProduct 也用同一份定义（见 usb_desc.c 的 usb_app_string），
 * 设备管理器里显示 "STC-Link / CMSIS-DAP"；接口名仍是
 * "STC-Link CMSIS-DAP v2" / "STC-Link CDC"。 */
#define DAP_STR_VENDOR   USB_STR_VENDOR
#define DAP_STR_PRODUCT  USB_STR_PRODUCT

/* 序列号不再写死：由 board_init() 用**芯片唯一 ID** 生成，见 board.h / board.c。
 * 就是纯芯片 ID：CHIPID0..6 的 14 位十六进制，例如 F784C9E40A0BCA。
 *   - 来自 STC8H 只读 CHIPID（xdata 0xFDE0，前 7 字节全球唯一），多台探针不会
 *     撞序列号；USB iSerialNumber 与 DAP_Info(0x03) 用同一个串；
 *   - 部分主机工具会把 VID/PID=0D28:0204 设备的序列号前 4 位当成板卡 ID，
 *     打印一条 "Board ID xxxx is not recognized" 提示（仅警告，不影响
 *     连接/调试；多数工具不解析序列号格式）。 */

/** 制造商名（DAP_Info ID 0x01）。返回长度含结尾 '\0'。 */
__STATIC_INLINE uint8_t DAP_GetVendorString(char *str)
{
    strcpy(str, DAP_STR_VENDOR);
    return (uint8_t)(sizeof(DAP_STR_VENDOR));
}

/** 产品名（DAP_Info ID 0x02）。必须**包含 "CMSIS-DAP" 子串**：
 *  主机端调试器靠 VID/PID(0D28:0204) + 产品串里的 "CMSIS-DAP" 识别这是
 *  CMSIS-DAP 探针；显示名由制造商串 + 产品串拼成 "STC-Link CMSIS-DAP"。 */
__STATIC_INLINE uint8_t DAP_GetProductString(char *str)
{
    strcpy(str, DAP_STR_PRODUCT);
    return (uint8_t)(sizeof(DAP_STR_PRODUCT));
}

/** 序列号（DAP_Info ID 0x03），与 USB iSerialNumber 相同：芯片唯一 ID 派生。 */
__STATIC_INLINE uint8_t DAP_GetSerNumString(char *str)
{
    const char *s = board_serial();
    uint8_t n = 0u;
    while ((str[n] = s[n]) != '\0') {
        n++;
    }
    return (uint8_t)(n + 1u); /* 含结尾 '\0'，与 DAP 规范一致 */
}

/* TARGET_FIXED = 0：目标信息类字符串统一返回 0（主机按"未知"处理）。 */
__STATIC_INLINE uint8_t DAP_GetTargetDeviceVendorString(char *str) { (void)str; return 0U; }
__STATIC_INLINE uint8_t DAP_GetTargetDeviceNameString(char *str)   { (void)str; return 0U; }
__STATIC_INLINE uint8_t DAP_GetTargetBoardVendorString(char *str)  { (void)str; return 0U; }
__STATIC_INLINE uint8_t DAP_GetTargetBoardNameString(char *str)    { (void)str; return 0U; }
/* 产品固件版本串：不提供（主机显示 DAP_FW_VER 即可）。 */
__STATIC_INLINE uint8_t DAP_GetProductFirmwareVersionString(char *str) { (void)str; return 0U; }

/*==========================================================================
 * 3. 时钟延时换算
 *
 * DAP.c 用 CPU_CLOCK / IO_PORT_WRITE_CYCLES / DELAY_SLOW_CYCLES 把主机请求的
 * SWJ 频率换算成 PIN_DELAY_SLOW() 的循环次数；SW_DP.c 用 PIN_DELAY_FAST()
 * 表示"最快档"。
 *
 * DELAY_SLOW_CYCLES = 20 的理由：PIN_DELAY_SLOW() 是 DAP.h 里的
 *   `volatile uint32_t count = delay; do { count -= 1; } while (count);`
 * 在 SDCC/8051 上 32 位递减 + 比较 + 分支实测约 15~25 个时钟，取 20 居中。
 * 这样 DAP_SWJ_Clock 报出去的频率不会比真实快太多（宁可慢，不可快）。
 * 上机后如果要校准，只需改这一个数。
 *
 * DELAY_FAST_CYCLES = 0：请求频率 >= MAX_SWJ_CLOCK(0) = 12MHz/(2+0) = 6MHz 时
 * 走"最快档"（不插 NOP）。8051 的位翻转本身到不了 6MHz，所以这是主机
 * 请求了过高频率时的兜底 —— 实际仍由指令开销限速。
 *========================================================================*/

#define DELAY_SLOW_CYCLES       20U
#define DELAY_FAST_CYCLES       0U

/*==========================================================================
 * 4. 端口初始化 / 复位 / 引脚（冷路径：用普通函数，可读性优先）
 *========================================================================*/

/** 建立 SWD 物理连接：SWCLK/SWDIO 推挽输出高、NRESET 释放。 */
__STATIC_INLINE void PORT_SWD_SETUP(void)
{
    /* SWCLK：推挽输出，空闲高 */
    PIN_SWCLK = 1;
    P3M0 |= BM_SWCLK;
    P3M1 &= (uint8_t)~BM_SWCLK;

    /* SWDIO：上一次 SWD_Sequence 可能以输入态收尾，这里切回推挽输出并释放总线 */
    PIN_SWDIO = 1;
    P3M0 |= BM_SWDIO;
    P3M1 &= (uint8_t)~BM_SWDIO;

    /* NRESET：准双向 + 锁存 1 = 弱上拉释放（不主动复位目标） */
    PIN_NRESET = 1;
    P5M0 &= (uint8_t)~BM_NRESET;
    P5M1 &= (uint8_t)~BM_NRESET;
}

/** JTAG 模式初始化：本工程 DAP_JTAG=0，该函数不会被 DAP.c 调用，
 *  但为了 DAP_config 模板完整性保留（等价于 SWD）。 */
__STATIC_INLINE void PORT_JTAG_SETUP(void)
{
    PORT_SWD_SETUP();
}

/** 断开 SWD：SWCLK/SWDIO 进高阻（不驱动目标总线），NRESET 保持弱上拉释放。 */
__STATIC_INLINE void PORT_OFF(void)
{
    /* 先把锁存写 1，再切高阻输入：避免切模式瞬间把目标 SWDIO 拉低 */
    PIN_SWCLK = 1;
    PIN_SWDIO = 1;
    P3M0 &= (uint8_t)~(BM_SWCLK | BM_SWDIO);
    P3M1 |= (uint8_t)(BM_SWCLK | BM_SWDIO);

    PIN_NRESET = 1;
    P5M0 &= (uint8_t)~BM_NRESET;
    P5M1 &= (uint8_t)~BM_NRESET;
}

/*==========================================================================
 * 5. SWJ / SWD 引脚访问（热路径：**宏**，每"位"调用一次）
 *
 * 为什么用宏而不是 inline 函数：SDCC 4.6 不内联 static inline，
 * 而 --stack-auto 下每次函数调用要压参 + 建栈帧（约 20~30 个时钟）。
 * SW_DP.c 里每一位都要调 2~3 次这些函数，函数化后实测 SWCLK 掉一半以上。
 * 宏展开出来就是一条 SETB/CLR/MOV C,bit，几个周期。
 *========================================================================*/

/* --- SWCLK/TCK：P3.2 --- */
#define PIN_SWCLK_TCK_IN()    ((uint32_t)P32)
#define PIN_SWCLK_TCK_SET()   (P32 = 1)
#define PIN_SWCLK_TCK_CLR()   (P32 = 0)

/* --- SWDIO/TMS：P3.4 --- */
#define PIN_SWDIO_TMS_IN()    ((uint32_t)P34)
#define PIN_SWDIO_TMS_SET()   (P34 = 1)
#define PIN_SWDIO_TMS_CLR()   (P34 = 0)
#define PIN_SWDIO_IN()        ((uint32_t)P34)
/* bit 可能是 0..32 的累加值（奇偶校验）或任意 32 位，这里只取最低位。 */
#define PIN_SWDIO_OUT(bit)    (P34 = (((bit) & 1u) ? 1 : 0))

/** SWDIO 切输出：先写锁存 1（避免准双向强下拉），再置推挽。 */
#define PIN_SWDIO_OUT_ENABLE() do { \
        PIN_SWDIO = 1;              \
        P3M0 |= BM_SWDIO;           \
        P3M1 &= (uint8_t)~BM_SWDIO; \
    } while (0)

/** SWDIO 切输入：准双向（等效开漏 + 弱上拉），读引脚得到目标真实电平。 */
#define PIN_SWDIO_OUT_DISABLE() do { \
        PIN_SWDIO = 1;               \
        P3M0 &= (uint8_t)~BM_SWDIO;  \
        P3M1 &= (uint8_t)~BM_SWDIO;  \
    } while (0)

/*==========================================================================
 * 6. JTAG 专用引脚（DAP_JTAG=0，硬件上没有）
 *
 * DAP.c 的 DAP_SWJ_Pins 在 DAP_SWD!=0 时仍会编译 PIN_TDI_IN / PIN_TDI_OUT /
 * PIN_TDO_IN / PIN_nTRST_IN / PIN_nTRST_OUT（用于应答 DAP_SWJ_Pins 的引脚回读），
 * 所以这些符号必须有定义。
 * 本板没有引出这 3 根线：输出忽略、输入固定 0（主机读到的就是"低"）。
 *========================================================================*/

__STATIC_INLINE uint32_t PIN_TDI_IN(void)   { return 0U; }
__STATIC_INLINE void     PIN_TDI_OUT(uint32_t bit)  { (void)bit; }
__STATIC_INLINE uint32_t PIN_TDO_IN(void)   { return 0U; }
__STATIC_INLINE uint32_t PIN_nTRST_IN(void) { return 0U; }
__STATIC_INLINE void     PIN_nTRST_OUT(uint32_t bit) { (void)bit; }

/*==========================================================================
 * 7. nRESET：P5.4 准双向
 *
 * 准双向语义：锁存 0 = 强下拉（把目标复位拉住）；锁存 1 = 弱上拉（释放）。
 * 这正是开漏 + 上拉的等效行为，不需要额外方向切换。
 *========================================================================*/

/* 目标软复位（SWD 写 AIRCR.SYSRESETREQ），实现在 swd_phys.c（完整镜像）。
 * PIN_nRESET_OUT(0) 会先调它，这样主机用 SWJ_Pins 拉 nRESET 时也能复位目标。 */
extern uint8_t swd_soft_reset_target(void);

/** 读目标复位脚电平：1 = 已释放（高），0 = 复位中（低）。 */
__STATIC_INLINE uint32_t PIN_nRESET_IN(void)
{
    return (uint32_t)PIN_NRESET;
}

/** 驱动目标复位：bit=0 拉低复位，bit=1 释放。 */
__STATIC_INLINE void PIN_nRESET_OUT(uint32_t bit)
{
    /* 主机端调试器的"复位"按钮通常不用 DAP_ResetTarget，而是用 DAP_SWJ_Pins
     * 把 nRESET 拉低再释放。板上 P5.4 还依赖 STC-ISP 里"复位脚用作 I/O 口"
     * 的选项，光拉脚可能完全没效果 —— 所以这里：**先让目标自己执行一次
     * SYSRESETREQ，再把脚摁住**。
     * 顺序不能反：目标被摁在复位里时 SWD 访问会失败，软复位就发不出去了。
     * swd_soft_reset_target() 内部自带保护：没连 SWD / 目标不响应时返回 0，
     * 不会在这里阻塞或误动作。 */
    if (!(bit & 1U)) {
        (void)swd_soft_reset_target(); /* 先 SYSRESETREQ，再拉低引脚 */
        PIN_NRESET = 0;                /* 强下拉：把目标摁在复位里 */
    } else {
        PIN_NRESET = 1;                /* 释放：准双向弱上拉，交给目标板电路 */
    }
}

/*==========================================================================
 * 8. 状态 LED
 *
 * 本板只有两颗灯：
 *   LED_DAP  （P3.6）-> DAP_HostStatus(CONNECTED)，即"调试器已连上"；
 *   LED_UART （P3.7）-> UART 活动指示（CDC 桥有数据收发时闪烁）。
 * DAP_HostStatus(RUNNING) 没有独立灯位，忽略（写成空实现，不能省符号）。
 *========================================================================*/

#define LED_CONNECTED_OUT(bit) do { \
        if ((bit) & 1U) { LED_ON(PIN_LED_DAP); } else { LED_OFF(PIN_LED_DAP); } \
    } while (0)

#define LED_RUNNING_OUT(bit) do { (void)(bit); } while (0)

/*==========================================================================
 * 9. 时间戳
 *
 * TIMESTAMP_CLOCK = 0（能力位不上报）时，主机不会请求时间戳，但：
 *   - SW_DP.c 的 SWD_Transfer 里 `if (request & DAP_TRANSFER_TIMESTAMP)`
 *     仍会调用 TIMESTAMP_GET()（编译期无法省略）；
 *   - DAP.c 的 DAP_SWJ_Pins 等待循环用 TIMESTAMP_GET() 做超时。
 *
 * 因此这里返回一个"每次 +1"的伪计数：只要它**能前进**，DAP_SWJ_Pins 的
 * do/while 就会在有限次内退出（TIMESTAMP_CLOCK=0 时命令层把 wait 压成 1），
 * 不会出现"目标不复位就死等"的问题。主机拿不到真实时间戳也无所谓。
 *========================================================================*/

__STATIC_INLINE uint32_t TIMESTAMP_GET(void)
{
    static uint32_t dap_fake_tick = 0;

    return dap_fake_tick++;
}

/*==========================================================================
 * 10. 初始化 / 复位
 *========================================================================*/

/** DAP_Setup() 调用：引脚进入"未连接"状态（高阻、不干扰目标）。 */
__STATIC_INLINE void DAP_SETUP(void)
{
    PORT_OFF();
}

/**
 * DAP_ResetTarget（CMSIS-DAP 0x0A）的"特殊复位"实现：
 * 软复位 + nRESET 拉低 20 ms + 释放，返回 1 表示"已执行"。
 *
 * 为什么不是只发一次 SYSRESETREQ：主机端对"复位"的期望是内核从复位向量
 * 重新开始；只写 AIRCR 对某些目标（复位脚没接、或目标侧复位电路参与）不够
 * 可靠，所以这里两条路都走：
 *   1. PIN_nRESET_OUT(0) 内部先发 SYSRESETREQ，再把 P5.4 拉低；
 *   2. board_delay_ms(20) 保持复位；
 *   3. PIN_nRESET_OUT(1) 释放；
 * 注意软复位只在 PIN_nRESET_OUT(0) 里发一次（避免同一次复位打两遍
 * SYSRESETREQ）。DAP_SWJ_Pins 的 nRESET 拉低路径也因此自动带上软复位。
 */
extern uint8_t swd_soft_reset_target(void);

__STATIC_INLINE uint8_t RESET_TARGET(void)
{
    PIN_nRESET_OUT(0U);       /* 内含 SYSRESETREQ，然后拉低 P5.4 */
    board_delay_ms(20u);      /* 保持复位 20ms */
    PIN_nRESET_OUT(1U);       /* 释放 */
    return 1U;
}

#endif /* __DAP_CONFIG_H__ */
