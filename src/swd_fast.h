/*
 * STC-Link —— 3 MHz SWD 汇编快路径接口
 *
 * 两个镜像都走 3 MHz 快路径：
 *   - 完整镜像 stc-link：链接 swd_fast.c（全展开，15 clocks/bit）；
 *   - 精简镜像 stc-link-lite：链接 swd_fast_lite.c（紧凑循环，SWDIO=P3.3，
 *     只保留快路径；12 KiB 预算内）。
 *
 * 调用约定（由 swd_phys.c 的 SWD_Transfer / lite swd_transfer 准备）：
 *   写：填 swd_fast_reqbyte / swd_fast_d0..d3 / swd_fast_parity，再调
 *       swd_fast_write_xfer()；读：填 swd_fast_reqbyte，再调
 *       swd_fast_read_xfer()；完成后 swd_fast_ack 是 3 bit ACK 原始值
 *       （1=OK, 2=WAIT, 4=FAULT，其它为协议错误），读数据在 d0..d3，
 *       swd_fast_parity_rx 是采到的奇偶位（0x00 或 0x80）。
 *
 * 这些变量都放在 __data（直接寻址内部 RAM），汇编才能用 1 周期的
 * `MOV A,direct` / `MOV direct,A` 访问它们。
 */

#ifndef STC_LINK_SWD_FAST_H
#define STC_LINK_SWD_FAST_H

#include <stdint.h>

extern __data uint8_t swd_fast_reqbyte; /* 8 bit 请求字节（start..park，LSB 先发） */
extern __data uint8_t swd_fast_d0;      /* 写：数据字节 0；读：收到的字节 0（LSB 先） */
extern __data uint8_t swd_fast_d1;
extern __data uint8_t swd_fast_d2;
extern __data uint8_t swd_fast_d3;
extern __data uint8_t swd_fast_parity;    /* 写：32 位数据的奇偶位（0/1） */
extern __data uint8_t swd_fast_parity_rx; /* 读：目标发来的奇偶位，左对齐到 bit7 */
extern __data uint8_t swd_fast_ack;       /* 本次传输的 ACK[2:0] 原始值 */

/** 3 MHz 写路径：请求 8 拍 + 转向 + ACK + 转向 + 32 数据 + 奇偶 + idle */
void swd_fast_write_xfer(void);

/** 3 MHz 读路径：请求 8 拍 + 转向 + ACK + 32 数据 + 奇偶 + 转向 + idle */
void swd_fast_read_xfer(void);

#endif /* STC_LINK_SWD_FAST_H */
