/*
 * STC-Link —— 全局配置
 *
 * 主时钟频率 + 公共头文件聚合。空操作等编译器相关扩展由
 * port/compiler.h 中的 STC_NOP() 提供。
 */

#ifndef STC_CONFIG_H
#define STC_CONFIG_H

#include "compiler.h"
#include "defs.h"
#include "stc8h.h"

/*==========================================================================
 * 主时钟频率
 *
 * 需与 STC-ISP 下载时选择的 IRC 频率一致，延时函数、波特率均按此计算。
 * 可在 xmake 命令行覆盖: xmake f --fosc=11059200
 *========================================================================*/

#ifndef MAIN_Fosc
#  define MAIN_Fosc 24000000UL /*!< 24MHz 默认值 */
#endif

/*==========================================================================
 * 常用 C 标准头
 *
 * 应用与命令层用到了 sprintf/strcmp 等函数，依赖这些头文件被传递包含，
 * 故在此保留（SDCC 提供精简版实现）。
 *========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#endif /* STC_CONFIG_H */
