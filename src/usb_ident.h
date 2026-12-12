/*
 * STC-Link —— USB 对外身份字符串（描述符与 DAP_Info 共用）
 *
 * 为什么单独拆一个头
 * ------------------
 * 完整镜像与精简镜像都只需要少量"对外身份"串（制造商 / 产品 / 接口名 /
 * 序列号），把它们抽到本头：usb_desc.c（USB 字符串描述符）与 DAP_config.h
 * （DAP_Info 应答）都从这里取，两处永远一致；精简镜像只依赖本头 + 设备栈，
 * 不必为了两个字符串去包含整个命令层配置。
 *
 * 改名约束（改之前先读）：
 *   * USB_STR_PRODUCT 必须包含 "CMSIS-DAP" 子串：主机端调试器靠
 *     VID:PID=0D28:0204 + 产品串里的 "CMSIS-DAP" 识别探针，改名会导致
 *     调试器找不到设备；
 *   * USB_STR_DAP_ITF 同理（部分工具还会按接口名筛选 v2 bulk 接口）。
 */

#ifndef STC_LINK_USB_IDENT_H
#define STC_LINK_USB_IDENT_H

/** 制造商名（USB iManufacturer 与 DAP_Info ID 0x01 共用）。 */
#define USB_STR_VENDOR   "STC-Link"

/** 产品名（USB iProduct 与 DAP_Info ID 0x02 共用）。
 *  主机工具通常把探测结果显示为 "<制造商> <产品>"，所以最终显示为
 *  "STC-Link CMSIS-DAP"。 */
#define USB_STR_PRODUCT  "CMSIS-DAP"

/** DAP v2 bulk 接口名（USB iInterface，接口 0）。 */
#define USB_STR_DAP_ITF  "STC-Link CMSIS-DAP v2"

/** CDC ACM 功能名（USB iInterface / IAD iFunction，仅完整镜像使用）。 */
#define USB_STR_CDC_ITF  "STC-Link CDC"

/** 序列号由 board.c 用芯片唯一 ID 生成（见 board.h）；USB iSerialNumber 与
 *  DAP_Info(0x03) 用同一个字符串，不会不一致。 */
extern const char *board_serial(void);

#endif /* STC_LINK_USB_IDENT_H */
