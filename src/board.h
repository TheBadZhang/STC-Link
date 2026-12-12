/*
 * STC-Link —— 板级引脚、LED 与延时
 *
 * 引脚分配（同一块 STC8H8K64U 板子的既有约定，已上机验证）：
 *
 *   P3.2  SWCLK      推挽输出，空闲高
 *   P3.4  SWDIO      完整镜像（DAP_LITE=0）的 SWDIO：推挽输出 / 准双向输入 动态切换
 *   P3.3  SWDIO      精简镜像（DAP_LITE=1，无 CDC）的 SWDIO；同时是完整镜像的 RTS
 *   P5.4  NRESET     准双向（等效开漏 + 内部弱上拉），高 = 释放
 *   P3.6  LED_DAP    推挽输出，低电平点亮
 *   P3.7  LED_UART   推挽输出，低电平点亮（带 CDC 的目标用作串口活动灯）
 *   P1.0  RXD2       串口桥（CDC 目标）
 *   P1.1  TXD2       串口桥（CDC 目标）
 *   P3.3  RTS        推挽输出，低有效（仅完整镜像；lite 里该位是 SWDIO）
 *   P3.5  DTR        推挽输出，低有效（仅完整镜像）
 *
 * 注意（硬件前提）：P5.4 上电默认是 RST 引脚，必须在 STC-ISP 的硬件选项里
 * 勾选"复位脚用作 I/O 口"，否则 NRESET 不可控（pyOCD 的 reset 会失效）。
 *
 * 注意（USB 引脚）：P3.0/P3.1 是 USB D-/D+，由 USB 外设接管；本工程所有
 * P3M0/P3M1 的读改写都只覆盖下面用到的位，永远不会把 P3.0/P3.1 翻成 GPIO。
 */

#ifndef STC_LINK_BOARD_H
#define STC_LINK_BOARD_H

#include "config.h"   /* MAIN_Fosc + STC8H SFR 定义（P32/P34/...、STC_NOP） */

/* ---- SWD 调试口 ---- */
#define PIN_SWCLK    P32

/* SWDIO 引脚：
 *   完整镜像（DAP_LITE=0）用 P3.4；
 *   精简镜像（DAP_LITE=1）没有 CDC，P3.3（本职工作 RTS）空出来，改作 SWDIO。
 * 两者在位掩码里不是同一位（P3.3=0x08 / P3.4=0x10），所以 BM_SWDIO 必须一起切。 */
#if DAP_LITE
#define PIN_SWDIO    P33
#define BM_SWDIO     0x08u /* P3.3（lite 里 RTS 不存在，没有位掩码冲突） */
#else
#define PIN_SWDIO    P34
#define BM_SWDIO     0x10u /* P3.4 */
#endif

#define PIN_NRESET   P54

/* ---- 指示灯（低电平点亮） ---- */
#define PIN_LED_DAP  P36
#define PIN_LED_UART P37
#define LED_ON(pin)  ((pin) = 0)
#define LED_OFF(pin) ((pin) = 1)

/* ---- CDC 桥流控（低有效，仅完整镜像 DAP_VARIANT_CDC 使用） ---- */
#define PIN_DTR P35
#define PIN_RTS P33

/* ---- PxM0/PxM1 位掩码（1 = 该位置位） ----
 * STC8H GPIO 模式: M1:M0 = 00 准双向, 01 推挽, 10 高阻输入, 11 开漏。
 * 这些掩码是 P3/P5 模式寄存器读改写的唯一合法入口（见文件头说明）。
 * BM_SWDIO 在上面的 SWDIO 引脚选择里定义。 */
#define BM_SWCLK    0x04u /* P3.2 */
#define BM_RTS      0x08u /* P3.3（仅完整镜像；lite 里该位是 SWDIO） */
#define BM_DTR      0x20u /* P3.5 */
#define BM_LED_DAP  0x40u /* P3.6 */
#define BM_LED_UART 0x80u /* P3.7 */
#define BM_NRESET   0x10u /* P5.4 */

/* SWDIO 方向切换（与已上机验证的 SW_DP 适配实现一致）：
 * 输出=推挽；输入=准双向（弱上拉，读引脚为真实电平）。 */
#define SWDIO_OUTPUT() do { \
        PIN_SWDIO = 1;              \
        P3M0 |= BM_SWDIO;           \
        P3M1 &= (uint8_t)~BM_SWDIO; \
    } while (0)

#define SWDIO_INPUT() do { \
        PIN_SWDIO = 1;               \
        P3M0 &= (uint8_t)~BM_SWDIO;  \
        P3M1 &= (uint8_t)~BM_SWDIO;  \
    } while (0)

/** 板级上电初始化：LED 熄灭、SWD 引脚高阻、NRESET 释放、流控脚无效。 */
void board_init(void);

/*==========================================================================
 * 芯片唯一 ID -> USB 序列号
 *
 * STC8H8K64U 出厂有 32 字节只读 CHIPID（xdata 0xFDE0，前 7 字节是全球唯一 ID）。
 * board_init() 里把它读出来当序列号：**纯芯片唯一 ID**（14 位十六进制），
 * 例如 F784C9E40A0BCA（实机）。不加前缀/后缀，也没有镜像 tag。
 *
 * USB iSerialNumber 与 DAP_Info(0x03) 用同一个字符串，不会不一致；
 * 多台探针靠芯片 ID 天然唯一，不需要手工分配。
 * 注意：部分主机工具会把 VID/PID=0D28:0204 设备的序列号前 4 位当成板卡 ID，
 * 因此会打印一条 "Board ID xxxx is not recognized" 提示（仅警告，连接/调试
 * 不受影响；多数工具根本不解析序列号格式）。
 *========================================================================*/

/**
 * 返回上面拼好的序列号字符串（board_init() 之后有效，静态缓冲区，勿改）。
 * 读不到 CHIPID（空片/异常）时退回 "STC8H8K64U"，保证还能枚举。
 */
const char *board_serial(void);

/**
 * 粗略毫秒延时（不依赖命令层的 Delayms，DAP 初始化之前也能用）。
 *
 * 实现按 MAIN_Fosc 换算（每轮约 12 个时钟），误差约 ±20%。
 * 只用于上电等待/闪烁，不用于 SWD 时序（那个由 DAP 自己的引脚延时做）。
 */
void board_delay_ms(uint16_t ms);

#endif /* STC_LINK_BOARD_H */
