/*
 * STC-Link —— USB 端点号、接口号与描述符入口
 *
 * 单一来源原则：端点号 / 接口号 / 字符串索引只在这里定义一次，
 * main.c（DAP 数据通路）、cdc_bridge.c（CDC 桥）、usb_desc.c（描述符字节）
 * 都用这里的宏，tools 侧的描述符检查脚本也按这套编号核对产物。
 *
 * STC8H8K64U 只有 EP0..EP5，且每个端点号只跑一个方向：
 *   EP0  控制（设备栈固定）
 *   EP1  DAP bulk OUT       0x01
 *   EP2  DAP bulk IN        0x82
 *   EP3  CDC 通知 IN        0x83   （16B interrupt）
 *   EP4  CDC 数据 OUT       0x04
 *   EP5  CDC 数据 IN        0x85
 *
 * 描述符全部是手写字节数组（见 usb_desc.c），设备栈只按下面的表操作端点，
 * 不再解析配置描述符。
 */

#ifndef STC_LINK_USB_DESC_H
#define STC_LINK_USB_DESC_H

#include <stdint.h>

#include "usb_ident.h"   /* USB_STR_* / board_serial（与命令层配置解耦） */
#include "stc_usb_dev.h" /* 设备栈：端点表类型 + 应用契约声明 */

/* ---- 端点地址 ---- */
#define DAP_OUT_EP  0x01u
#define DAP_IN_EP   0x82u
#define CDC_INT_EP  0x83u
#define CDC_OUT_EP  0x04u
#define CDC_IN_EP   0x85u

/* ---- 接口号（必须与描述符里的 bInterfaceNumber 一致） ---- */
#define DAP_INTF_NUM      0u
#define CDC_CTRL_INTF_NUM 1u
#define CDC_DATA_INTF_NUM 2u

/* ---- 字符串索引（USB iXxx 字段） ---- */
#define STR_IDX_LANGID       0u
#define STR_IDX_MANUFACTURER 1u
#define STR_IDX_PRODUCT      2u
#define STR_IDX_SERIAL       3u
#define STR_IDX_DAP_ITF      4u
#define STR_IDX_CDC_ITF      5u

/* ---- 配置描述符总长度 / 接口数 ----
 * DAP_VARIANT_CDC=1（完整镜像）：3 接口 / 5 端点，98B。
 * DAP_VARIANT_CDC=0（lite 镜像）：2 接口 + 1 个 IAD，49B。 ---- */
#if DAP_VARIANT_CDC
#define USB_CONFIG_TOTAL_LEN 98u
#define USB_NUM_INTERFACES   3u
#else
/* 非 CDC 变体（lite 镜像 stc-link-lite）：也做成"组合设备"
 * （2 接口 + 1 个 IAD）。
 * Windows 只在组合设备上把 MS OS 2.0 兼容 ID 套到**接口子节点**上；
 * 单接口固件会让 compatible ID 无处可套，现象是"设备在，但代码 28：没有兼容驱动"。
 * 第二个接口不给端点、与接口 0 同属一个 IAD，usbccgp 仍只建一个子节点。 */
#define USB_CONFIG_TOTAL_LEN 49u
#define USB_NUM_INTERFACES   2u
#endif

#endif /* STC_LINK_USB_DESC_H */
