/*
 * STC-Link —— SWD 物理层接口（两个镜像共用）
 *
 * 位操作全部在 P3.2 (SWCLK) 与 SWDIO 上软件模拟：
 *   SWDIO：完整镜像用 P3.4，lite 镜像用 P3.3（见 board.h 的 DAP_LITE 分支）；
 *   NRESET 在 P5.4（准双向模拟开漏；P5.4 需在 STC-ISP 里设为 I/O）。
 *
 * 本头是两个镜像唯一的 SWD 接口：
 *   - 完整镜像：swd_phys.c 里的命令层适配（SWJ_Sequence / SWD_Sequence /
 *     SWD_Transfer）与目标软复位也用它，供 dap/DAP.c 调用；
 *   - lite 镜像：main_lite.c 直接调用下面的 swd_* API（不经过命令层适配）。
 */

#ifndef STC_LINK_SWD_PHYS_H
#define STC_LINK_SWD_PHYS_H

#include <stdint.h>

/* ---- CMSIS-DAP Transfer Request 位 ----
 * 完整镜像里 DAP.h 也会定义这组同名宏（值相同、写法不同）。
 * 用 #ifndef 挡住重复定义：谁先被包含就保留谁的定义，避免 "macro redefined"。 */
#ifndef DAP_TRANSFER_APnDP
#define DAP_TRANSFER_APnDP        0x01u
#define DAP_TRANSFER_RnW          0x02u
#define DAP_TRANSFER_A2           0x04u
#define DAP_TRANSFER_A3           0x08u
#define DAP_TRANSFER_MATCH_VALUE  0x10u
#define DAP_TRANSFER_MATCH_MASK   0x20u
#define DAP_TRANSFER_TIMESTAMP    0x80u

/* ---- CMSIS-DAP Transfer Response 位 ---- */
#define DAP_TRANSFER_OK       0x01u
#define DAP_TRANSFER_WAIT     0x02u
#define DAP_TRANSFER_FAULT    0x04u
#define DAP_TRANSFER_ERROR    0x08u
#define DAP_TRANSFER_MISMATCH 0x10u
#endif

/* ---- Debug Port 寄存器地址（A[3:2]） ---- */
#ifndef DP_ABORT
#define DP_ABORT     0x00u
#define DP_IDCODE    0x00u
#define DP_CTRL_STAT 0x04u
#define DP_SELECT    0x08u
#define DP_RDBUFF    0x0Cu
#endif

/* ---- 时钟档位 ----
 * 完整镜像：1/2 MHz 走 C 位翻转慢路径，>= 3 MHz 走 swd_fast.c 的 15-clock/bit
 * 汇编快路径（实际 3.01056 MHz）；
 * lite 镜像：swd_transfer 固定走 swd_fast_lite.c 的 3 MHz 快路径（turnaround
 * 固定 1，无慢速通道）；SWJ_Sequence / SWD_Sequence 仍用约 1 MHz 的 C 位操作。 */
#if !DAP_LITE
#define SWD_MAX_HZ   3000000UL /* 完整镜像请求上限（3 MHz 快路径） */
#define SWD_FAST_HZ  3000000UL /* >= 此频率走 swd_fast.c 汇编快路径 */
#endif

/* DAP_SWD_Configure 写入的全局参数（命令层 -> 物理层） */
extern __data uint8_t swd_turnaround;  /* 1..4 个 SWCLK */
extern __data uint8_t swd_data_phase;  /* WAIT/FAULT 时是否带数据相位 */
extern __data uint8_t swd_idle_cycles; /* 每次传输后的空闲时钟数 */

/** 配置 SWD 引脚为调试状态（SWCLK/SWDIO 输出高、NRESET 释放） */
void swd_port_setup(void);

/** 释放 SWD 引脚（SWCLK/SWDIO 高阻、NRESET 释放） */
void swd_port_off(void);

/** 设置 SWCLK 频率（Hz）；本实现按整数分频近似，超出能力时自动钳位 */
void swd_set_clock(uint32_t hz);

/** SWJ_Sequence：从 data 依次移出 count 个 bit（LSB first），SWDIO 输出 */
void swj_sequence(uint16_t count, __xdata uint8_t *data);

/** SWD_Sequence：info bit7=1 表示读入，bit[5:0]=时钟数（0 表示 64） */
void swd_sequence(uint8_t info, __xdata uint8_t *swdo, __xdata uint8_t *swdi);

/**
 * 完成一次 SWD 传输（请求 + 应答 + 数据相位）。
 *
 * @param req  A[3:2] | RnW | APnDP（CMSIS-DAP 的 request_value）
 * @param data 读时写入 4 字节；写时取出 4 字节（不可为 NULL）
 * @return DAP_TRANSFER_OK / WAIT / FAULT / ERROR
 */
uint8_t swd_transfer(uint8_t req, __data uint8_t *data);

/** 按 DAP_SWJ_Pins 语义写引脚（select 位 0=SWCLK,1=SWDIO,7=NRESET） */
void swd_pins_write(uint8_t value, uint8_t select);

/** 读回引脚状态（同上位定义） */
uint8_t swd_pins_read(void);

/** 通过 NRESET 复位目标（拉低 20ms -> 释放 -> 等 20ms） */
void swd_reset_target(void);

/** 粗略微秒延时（用于 DAP_Delay / SWJ_Pins 的 wait 参数） */
void swd_delay_us(uint32_t us);

#endif /* STC_LINK_SWD_PHYS_H */
