/*
 * STC-Link —— 编译器 / 目标平台抽象层
 *
 * 本工程用 SDCC + C11 构建。所有与编译器相关的
 * 扩展语法都集中在本文件，业务代码只使用这里的宏与 <stdint.h> 类型。
 *
 * 目标平台: STC8H8K64U (MCS-51 核, 64KB Flash / 256B IRAM / 8KB XRAM)
 * 工具链  : SDCC 4.6+, -mmcs51, --std=c11
 */

#ifndef STC_PORT_COMPILER_H
#define STC_PORT_COMPILER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/*==========================================================================
 * 目标平台校验
 *========================================================================*/

#if !defined(__SDCC)
#  error "本工程使用 SDCC 编译，请通过 xmake 构建（xmake 会自动选择 stc8h 工具链）"
#endif

#if !defined(__SDCC_mcs51)
#  error "目标架构必须是 MCS-51，请用 xmake f -a mcs51 或 xmake 默认配置"
#endif

/*==========================================================================
 * 中断服务函数
 *
 * 传统 8051 编译器写法:  void Foo(void) interrupt 4 { ... }
 * 本工程写法      :  STC_ISR(Foo, UART1_VECTOR) { ... }
 *
 * SDCC 会依据 __interrupt(n) 自动生成 0x0003 + 8*n 处的向量跳转，
 * 因此不再需要额外的中断向量表汇编文件。
 *========================================================================*/

#define STC_ISR(name, vector) void name(void) __interrupt(vector)

/*: 向量号常量（与 SDCC __interrupt(n) 的 n 一致） */
#define STC_VEC_INT0 0  /*!< 外部中断 0        (0x0003) */
#define STC_VEC_TMR0 1  /*!< 定时器 0          (0x000B) */
#define STC_VEC_INT1 2  /*!< 外部中断 1        (0x0013) */
#define STC_VEC_TMR1 3  /*!< 定时器 1          (0x001B) */
#define STC_VEC_UART1 4 /*!< 串口 1            (0x0023) */
#define STC_VEC_ADC 5   /*!< ADC / LVD / PWM   (0x002B) */
#define STC_VEC_LVD 6   /*!< LVD / ACD        (0x0033) */
#define STC_VEC_PCA 7   /*!< PCA               (0x003B) */
#define STC_VEC_UART2 8 /*!< 串口 2            (0x0043) */
#define STC_VEC_SPI 9   /*!< SPI               (0x004B) */
#define STC_VEC_INT2 10 /*!< 外部中断 2        (0x0053) */
#define STC_VEC_INT3 11 /*!< 外部中断 3        (0x005B) */
#define STC_VEC_TMR2 12 /*!< 定时器 2          (0x0063) */
#define STC_VEC_TMR3 19 /*!< 定时器 3          (0x0093) */
#define STC_VEC_TMR4 20 /*!< 定时器 4          (0x009B) */
#define STC_VEC_UART3 17 /*!< 串口 3           (0x00A3) */
#define STC_VEC_UART4 18 /*!< 串口 4           (0x00AB) */

/*==========================================================================
 * 内联汇编 / 空操作
 *========================================================================*/

/** 单条 NOP（等价于传统 8051 编译器的 _nop_()） */
#define STC_NOP() __asm NOP __endasm

/*==========================================================================
 * 辅助宏
 *========================================================================*/

/** 显式忽略未使用参数，避免 SDCC 的 unused parameter 告警 */
#define STC_UNUSED(x) ((void)(x))

/** 编译期断言（C11 原生），失败时给出可读信息 */
#define STC_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)

/*
 * 内存空间说明（业务代码直接使用 SDCC 原生关键字，不再二次封装）：
 *
 *   __xdata  外部数据空间 —— STC8H8K64U 有 8KB，大数据缓冲区放这里
 *   __code   程序空间     —— 常量表放这里（ledNum[] 之类）
 *   __data   可直接寻址内部 RAM（0x00-0x7F，访问最快，容量很小）
 *   __idata  间接寻址内部 RAM（0x00-0xFF）
 *   __sbit   位寻址变量 / 可位寻址 SFR 的某一位
 *   __bit    位变量
 *   __at()   绝对地址定位
 */

#endif /* STC_PORT_COMPILER_H */
