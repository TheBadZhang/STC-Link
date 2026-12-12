/*
 * STC-Link —— GCC 风格扩展语法在 SDCC 下的兼容层
 *
 * 为什么需要这个头
 * ----------------
 * DAP 命令层（dap/DAP.c、DAP.h）用了一些 GCC / CMSIS 风格的写法：
 *   - GCC 属性语法 `__attribute__((weak))` / `__attribute__((packed))`；
 *   - `__WEAK` / `__PACKED` / `__ALIGNED(x)` 等宏；
 *   - CMSIS 风格内联修饰 `__STATIC_INLINE` / `__STATIC_FORCEINLINE`。
 * SDCC 不支持这些写法，直接编译会报 syntax error / 未定义。
 *
 * 使用位置
 * --------
 *   - DAP_config.h 第一行 include 本头（命令层的惯例：DAP_config.h 必须最先
 *     被包含），之后 DAP.c / DAP.h 才编得过。
 *
 * 【为什么 __PACKED 必须定义成"空"而不是 __attribute__((packed))】
 * SDCC 的 mcs51 目标本来就没有结构体对齐填充（所有成员按字节紧密排布），
 * 定义成空宏即可得到 packed 效果；定义成别的符号会让 `} __PACKED;` 变成
 * "声明一个名为 __PACKED 的变量"，语义全错。
 *
 * 【为什么 __WEAK 定义成空】
 * SDCC 没有 ELF 的 weak 语义。本工程约定：不依赖 weak 覆盖，所有 __WEAK
 * 函数要么用默认实现，要么由应用显式提供实现（见 DAP_config.h 的说明）。
 */

#ifndef STC_PORT_SDCC_COMPAT_H
#define STC_PORT_SDCC_COMPAT_H

#if defined(__SDCC)

/* GCC 属性语法整体吞掉：`__attribute__((packed, aligned(4)))` → 空 */
#ifndef __attribute__
#define __attribute__(x)
#endif

/* 弱符号 / 段属性 / 对齐属性：SDCC 下都退化成"没有" */
#define __WEAK
#define __PACKED
#define __PACKED_STRUCT
#define __PACKED_UNION
#define __ALIGNED(x)
#define __USED
#define __ALIGN_BEGIN
#define __ALIGN_END

/* CMSIS 风格内联修饰（DAP.h 会用到） */
#ifndef __STATIC_INLINE
#define __STATIC_INLINE static inline
#endif
#ifndef __STATIC_FORCEINLINE
#define __STATIC_FORCEINLINE static inline
#endif

#endif /* __SDCC */

#endif /* STC_PORT_SDCC_COMPAT_H */
