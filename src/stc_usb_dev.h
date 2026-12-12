/*
 * STC-Link —— STC8H8K64U USB 设备栈（专用实现，无移植层）
 *
 * 设计目标
 * =========================================
 *   1. **只服务 STC8H8K64U 的 USB 设备控制器**，不追求可移植性：EP0..EP5
 *      固定分配、FS-only、无 HS/ISO/多总线/多 DC 驱动概念。
 *   2. **没有任何函数指针回调**：栈在需要应用配合的地方直接调用应用提供的
 *      普通函数（描述符、类请求）；端点数据由应用在主循环里**轮询**收发
 *      （ISP 中断只做总线复位、EP0 控制传输、清状态位，不搬 64B 数据）。
 *   3. 没有 OSAL / 链表 / 环形缓冲 / 内存池 / 动态内存 / 描述符解析状态机。
 *      EP1..EP5 的包长和方向来自**静态端点表**（usb_dev_ep_cfg），
 *      SET_CONFIGURATION 只是按表写一遍寄存器。
 *
 * 端点模型（STC8H 每个端点号只有一组 IN/OUT 寄存器，同一时刻只跑一个方向）
 * ==============================================================
 *   EP0  控制传输（双向，包长固定 64）
 *   EP1..EP5 由 usb_dev_ep_cfg[] 指定方向与包长（见应用侧 usb_desc.c）
 *
 * 应用必须实现 / 提供的东西（全部是普通符号，链接期直接调用）
 * ========================================================
 *   描述符 const 数组：usb_dev_device_desc / usb_dev_config_desc /
 *     usb_dev_bos_desc / usb_dev_msos2_desc
 *   端点表：usb_dev_ep_cfg[]（addr == 0 结束）
 *   字符串：const char *usb_app_string(uint8_t index)
 *   类请求：int8_t usb_app_class_setup(...)（CDC ACM 在这里处理）
 *   额外描述符：usb_app_extra_desc(...)（HID 报告描述符 0x22 等栈不认识的类型）
 *
 * 线程/中断模型
 * =============
 *   - usb_dev_irq() 在 USB 中断上下文执行：总线复位 + EP0 控制传输 + 清标志。
 *   - usb_ep_in_send / usb_ep_in_busy / usb_ep_out_count / usb_ep_out_fetch
 *     只在**主循环**调用；内部临时关闭 USB 中断（IE2.7），保证 USB 间址
 *     寄存器序列（INDEX -> INCSR -> FIFO）不被 USB 中断打断。UART 等其它
 *     中断和 EA 不受影响。
 *   - usb_dev_irq_suspend/resume：主循环执行深调用链（DAP 命令层）时临时
 *     关/开 USB 中断，避免中断嵌套把仅 ~220B 的 IRAM 栈打穿。
 */

#ifndef STC_USB_DEV_H
#define STC_USB_DEV_H

#include <stdint.h>

#include "config.h" /* SFR（USBADR/USBDAT/IE2/P_SW2/...）+ STC_ISR + USB_VECTOR */

/* 数据端点单包上限（STC8H 全速 bulk 64B；本工程所有数据端点都是 64B） */
#define USB_EP_MPS      64u
#define USB_EP_NO_PACKET 0xFFu /* usb_ep_out_count() 的"没有包"返回值 */

/*==========================================================================
 * 0. 编译期开关：额外描述符钩子（USB_DEV_EXTRA_DESC）
 *
 * EP0 的 GET_DESCRIPTOR 对"设备栈不认识的描述符类型"（典型是 HID 报告
 * 描述符 0x22）可以转给应用钩子 usb_app_extra_desc()。这是一个**可选功能**，
 * 默认关闭：
 *
 *   - 默认 0：不编译、也不引用该钩子。stc-link / stc-link-lite 必须保持 0：
 *     实测钩子的代价是 stc-link +162B、stc-link-lite +130B，而 lite 的
 *     12 KiB 硬预算（12,288B）原本只剩 84B；且 SDCC 的 sdld 不做函数级
 *     垃圾回收（未被引用的桩函数同样会进镜像），所以哪怕"只加一个没人
 *     调用的桩"也会改变 .hex（实测 +56B）。
 *   - 需要额外描述符的目标（如 USB HID+CDC 复合示例）在 xmake 的 defines
 *     里加 USB_DEV_EXTRA_DESC=1，并在应用里实现 usb_app_extra_desc()。
 *========================================================================*/
#ifndef USB_DEV_EXTRA_DESC
#  define USB_DEV_EXTRA_DESC 0
#endif

/** SETUP 包（USB 2.0 §9.3，8 字节，字段按小端存放）。
 *  SDCC mcs51 的结构体没有对齐填充，可以直接按字节存放。 */
struct usb_setup_packet {
    uint8_t bmRequestType;
    uint8_t bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
};

/** 一个数据端点的静态配置：地址（bit7 = IN）与包长。 */
typedef struct {
    uint8_t addr;
    uint8_t mps;
} usb_ep_cfg_t;

/*==========================================================================
 * 1. 应用侧契约（由应用侧 usb_desc.c 等实现）
 *========================================================================*/

/** 设备描述符，固定 18 字节。 */
extern const uint8_t usb_dev_device_desc[18];

/** 配置描述符集合（含接口/端点描述符），总长取自 wTotalLength[2..3]。 */
extern const uint8_t usb_dev_config_desc[];

/** BOS 描述符 33B（bcdUSB >= 0x0201 时主机才会来要）。 */
extern const uint8_t usb_dev_bos_desc[33];
/** MS OS 2.0 描述符集合 170B（vendor code 0x20）。 */
extern const uint8_t usb_dev_msos2_desc[170];

/** 数据端点表（EP1..EP5 中实际用到的那些），用 {0, 0} 结束。
 *  本表就是 SET_CONFIGURATION / 总线复位时写硬件的唯一依据。 */
extern const usb_ep_cfg_t usb_dev_ep_cfg[];

/** 字符串描述符的 ASCII 内容（index = 1..N）；返回 NULL 表示该索引不存在。
 *  STC8H 设备栈在发送时逐字节转成 UTF-16LE（bLength = 2 + 2*strlen）。 */
const char *usb_app_string(uint8_t index);

/**
 * 类请求（bmRequestType 的 type 字段 = 0x20）。在 USB 中断上下文被直接调用。
 *
 * @param setup    8 字节 SETUP 包
 * @param out_data 控制写的数据阶段收到的字节（out_len 为 0 时无意义）
 * @param out_len  控制写数据阶段的实际字节数
 * @param in_data  返回：控制读的应答数据指针（NULL = 无数据阶段）
 * @param in_len   返回：应答数据长度
 * @return 0 = 已处理（按 in_data/in_len 回 IN 数据或状态阶段）；-1 = STALL
 */
int8_t usb_app_class_setup(const struct usb_setup_packet *setup,
                           const uint8_t *out_data, uint8_t out_len,
                           const uint8_t **in_data, uint16_t *in_len);

/**
 * 额外描述符钩子：EP0 标准请求 GET_DESCRIPTOR 遇到**设备栈不认识的描述符类型**
 * （目前即除 DEVICE(0x01) / CONFIGURATION(0x02) / STRING(0x03) / BOS(0x0F) 之外的
 * 全部类型，典型是 HID 报告描述符 0x22）时调用。
 *
 * 与 usb_app_class_setup 一样，本函数由设备栈**直接调用**（无函数指针），并且
 * 运行在 USB 中断上下文：只能返回 __code 空间的静态数组，不能做耗时操作。
 *
 * @param type  wValue 高字节：描述符类型（0x22 = HID REPORT）。
 * @param index wValue 低字节：描述符索引（报告描述符通常为 0）。
 * @param len   返回：描述符字节数（指向 __code 的常量）。返回 NULL 时可为 0。
 * @return __code 描述符指针；返回 NULL（或 *len == 0）表示应用也不提供该描述符，
 *         设备栈对这次 GET_DESCRIPTOR 回 STALL。
 *
 * 注意：只有编译期开关 USB_DEV_EXTRA_DESC = 1 时设备栈才会引用/调用本函数
 * （见文件开头 §0；默认 0 是为了让 DAP 镜像逐字节不变且不撑破 lite 的
 * 12 KiB 预算）。启用后本符号是**强引用**，应用必须提供实现；没有额外描述符
 * 的应用可给一个恒返回 NULL 的桩（见 usb_desc.c）。
 */
const __code uint8_t *usb_app_extra_desc(uint8_t type, uint8_t index, uint16_t *len);

/*==========================================================================
 * 2. 设备栈 API
 *========================================================================*/

/** 初始化 USB 控制器（IRC48M、USBCLK/USBCON、EP0、各中断使能 + EUSB）。
 *  调用后应用只需 EA = 1；硬件初始化之外不碰 USB 寄存器。 */
void usb_dev_init(void);

/** 主机是否已完成 SET_CONFIGURATION（返回 0 = 未配置）。
 *  应用在主循环轮询它判断"重新枚举/重新配置"，用来丢弃上一次会话的残留数据。 */
uint8_t usb_dev_configured(void);

/** 发送一包 IN 数据（ep = 端点地址 0x01..0x85 或端点号 1..5，内部取低 4 位；
 *  长度 <= 该端点的 wMaxPacketSize，本工程数据端点都 <= 64）。
 *  上一包还没被主机取走时返回 -1（调用方应保留数据、下一轮重试）。
 *  数据指针是 __xdata 指针（本工程所有端点缓冲都在 XRAM，movx 直取最快）。 */
int8_t usb_ep_in_send(uint8_t ep, const __xdata uint8_t *data, uint8_t len);

/** IN 端点是否还有包在 FIFO 里（主机尚未取走）：1 = 忙。 */
uint8_t usb_ep_in_busy(uint8_t ep);

/** OUT 端点 FIFO 里这一包的字节数：USB_EP_NO_PACKET = 没有包，
 *  0 = 零长度包（主机用它结束一次整数倍长度的写）。 */
uint8_t usb_ep_out_count(uint8_t ep);

/** 取走一包 OUT 数据并 ACK（返回实际字节数；0 = 没有包/零长度包）。
 *  主机 -> 目标的背压靠"不调用本函数"实现：不取走 = 不 ACK = 硬件 NAK。 */
uint8_t usb_ep_out_fetch(uint8_t ep, __xdata uint8_t *buf);

/** 临时关闭/恢复 USB 中断（只关 IE2.7，保留 EA 与 UART2 等其它中断）。 */
void usb_dev_irq_suspend(void);
void usb_dev_irq_resume(void);

/* USB 中断服务函数：**声明**放在本头里，让含 main() 的 TU 能生成向量跳转
 * （SDCC 只在含 main 的编译单元生成中断向量表）。定义在 stc_usb_dev.c。 */
STC_ISR(usb_dev_irq, USB_VECTOR);

#endif /* STC_USB_DEV_H */
