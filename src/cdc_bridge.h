/*
 * STC-Link —— CDC ACM <-> UART2 桥（仅 DAP_VARIANT_CDC 目标）
 *
 * 分工：
 *   - 类请求（SET/GET_LINE_CODING、SET_CONTROL_LINE_STATE）在 USB 中断上下文
 *     被设备栈直接调用：只记录参数/置标志，真正的动作（改波特率/改引脚）
 *     留给主循环。
 *   - 数据搬运全部在主循环轮询：USB OUT 放得下才取走（不取 = 硬件 NAK 背压），
 *     UART 收到的字节攒够一包就发 EP5 IN。
 */

#ifndef STC_LINK_CDC_BRIDGE_H
#define STC_LINK_CDC_BRIDGE_H

#include <stdint.h>


#if DAP_VARIANT_CDC

#include "usb_desc.h" /* 设备栈 + 端点宏 */

/** 初始化 UART2 与接收/发送环。在 board_init() 之后、USB 初始化之前调用。 */
void cdc_bridge_init(void);

/** 主循环轮询：line coding 生效 + USB<->UART 双向搬运 + SERIAL_STATE 通知。 */
void cdc_bridge_poll(void);

/** LED_UART 串口活动指示（放在主循环，chry_dap_led_update 里调用）。 */
void cdc_bridge_led_update(void);

/** 会话状态复位（由 main.c 在 USB 重新配置时调用）。 */
void cdc_bridge_on_configured(void);
void cdc_bridge_on_reset(void);

/** 类请求处理（设备栈在 USB 中断上下文直接调用）。
 *  @return 0 = 已处理；-1 = 不认识 → STALL */
int8_t cdc_bridge_class_setup(const struct usb_setup_packet *setup,
                              const uint8_t *out_data, uint8_t out_len,
                              const uint8_t **in_data, uint16_t *in_len);

#else /* !DAP_VARIANT_CDC —— 非 CDC 目标：编译成空操作，调用点不用到处 #if */

#define cdc_bridge_init()          do { } while (0)
#define cdc_bridge_poll()          do { } while (0)
#define cdc_bridge_led_update()    do { } while (0)
#define cdc_bridge_on_configured() do { } while (0)
#define cdc_bridge_on_reset()      do { } while (0)

#endif /* DAP_VARIANT_CDC */

#endif /* STC_LINK_CDC_BRIDGE_H */
