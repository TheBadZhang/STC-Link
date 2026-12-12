/*
 * STC-Link —— STC8H8K64U 主程序（专用 USB 设备栈 + DAP 命令层）
 *
 * 启动顺序（顺序不能变）：
 *   1. P_SW2 |= 0x80  -> EAXFR，允许访问扩展 SFR（IRC48MCR 等在 xdata 区）
 *   2. board_init()   -> LED / SWD 引脚 / NRESET 进入安全状态
 *   3. cdc_bridge_init()（仅 CDC 目标）-> UART2 + 环形缓冲
 *   4. chry_dap_init() -> DAP_Setup + 请求/响应队列清零（纯应用状态，不碰 USB）
 *   5. usb_dev_init() -> USB 硬件初始化（IRC48M/P3.0/P3.1/USBCLK/EP0/中断使能），
 *      函数末尾打开 EUSB（IE2.7）
 *   6. EA = 1         -> 全局开中断，USB 中断这才真正开始服务
 *
 * 中断向量：
 *   USB 向量（0x00CB）由设备栈 stc_usb_dev.c 定义中断函数；
 *   SDCC 只在**含 main 的 TU** 生成中断向量表，而该 TU 必须看到带
 *   __interrupt 的声明 —— 所以本文件必须包含 stc_usb_dev.h（经由 usb_desc.h），
 *   并且**不能**再写 STC_ISR(usb_dev_irq, USB_VECTOR)（会重复定义/error 71）。
 *   UART2 向量（0x0043，仅 CDC 目标）同理：函数体在 cdc_bridge.c，本文件声明。
 */

#include "config.h" /* MAIN_Fosc + SFR + STC_ISR */
#include "board.h"
#include "usb_desc.h" /* usb_ident.h + STC8H 设备栈（含 USB ISR 的 STC_ISR 声明） */
#include <string.h>

#include "DAP_config.h" /* 必须在 DAP.h 之前 */
#include "DAP.h"
#include "cdc_bridge.h"

#if DAP_VARIANT_CDC
/* UART2 中断定义在 cdc_bridge.c；这里声明一次让 SDCC 在 main TU 里生成向量。 */
STC_ISR(uart2_isr, UART2_VECTOR);
#endif

/**
 * 唯一固件形态（DAP v2 + CDC ACM 复合）：USB 栈配置与 DAP 数据通路都只此一套，
 * 没有按变体裁剪的初始化步骤。
 */
/*==========================================================================
 * 1. 队列状态与缓冲区
 *========================================================================*/

static volatile uint8_t USB_RequestIndexI; /* 主循环：写入位置 */
static volatile uint8_t USB_RequestIndexO; /* 主循环：取出位置 */
static volatile uint8_t USB_RequestCountI;
static volatile uint8_t USB_RequestCountO;

static volatile uint8_t USB_ResponseIndexI;
static volatile uint8_t USB_ResponseIndexO;
static volatile uint8_t USB_ResponseCountI;
static volatile uint8_t USB_ResponseCountO;

static __xdata uint8_t USB_Request[DAP_PACKET_COUNT][DAP_PACKET_SIZE];
static __xdata uint8_t USB_Response[DAP_PACKET_COUNT][DAP_PACKET_SIZE];
static __xdata uint8_t USB_RespSize[DAP_PACKET_COUNT];

/* 上一次看到的"已配置"状态（轮询 usb_dev_configured() 得到） */
static uint8_t s_cfg_seen;

/*==========================================================================
 * 2. 会话复位：主机重新配置/重新枚举时丢弃上一次会话的残留数据
 *========================================================================*/

static void dap_session_reset(void)
{
    USB_RequestIndexI = 0U;
    USB_RequestIndexO = 0U;
    USB_RequestCountI = 0U;
    USB_RequestCountO = 0U;
    USB_ResponseIndexI = 0U;
    USB_ResponseIndexO = 0U;
    USB_ResponseCountI = 0U;
    USB_ResponseCountO = 0U;
}

/** 轮询"已配置"状态变化。返回 1 = 当前已配置（可以收发数据）。 */
static uint8_t dap_poll_config(void)
{
    uint8_t cfg = usb_dev_configured();

    if (cfg != s_cfg_seen) {
        s_cfg_seen = cfg;
        dap_session_reset();
#if DAP_VARIANT_CDC
        cdc_bridge_on_reset();
        if (cfg != 0u) {
            cdc_bridge_on_configured();
        }
#endif
    }
    return cfg;
}

/*==========================================================================
 * 3. 初始化
 *========================================================================*/

void chry_dap_init(void)
{
    /* USB 硬件初始化在 usb_dev_init() 里（main.c 调用），这里只准备应用状态。 */
    DAP_Setup(); /* 引脚进"未连接"状态 + 默认 SWJ 时钟换算 */
    s_cfg_seen = 0u;
    dap_session_reset();
}

/*==========================================================================
 * 4. 主循环：取请求 -> 执行 -> 发送响应
 *========================================================================*/

void chry_dap_handle(void)
{
    uint8_t n;

    if (dap_poll_config() == 0u) {
        return;
    }

    /* ---- 1) EP1 OUT -> 请求队列 --------------------------------------
     * 队列满时不取包（硬件自动 NAK）：主机侧 WriteFile 被限速，不丢数据。 */
    while ((uint8_t)(USB_RequestCountI - USB_RequestCountO) != DAP_PACKET_COUNT) {
        n = usb_ep_out_count(DAP_OUT_EP);
        if (n == USB_EP_NO_PACKET) {
            break;
        }
        (void)usb_ep_out_fetch(DAP_OUT_EP, USB_Request[USB_RequestIndexI]);
        if (n == 0u) {
            continue; /* 零长度包：只 ACK，不入队 */
        }
        if (USB_Request[USB_RequestIndexI][0] == ID_DAP_TransferAbort) {
            /* 中止包不入队：只置标志，交给 DAP_Transfer 主循环尽早退出 */
            DAP_TransferAbort = 1U;
            continue;
        }
        USB_RequestIndexI = (uint8_t)(USB_RequestIndexI + 1U);
        if (USB_RequestIndexI == DAP_PACKET_COUNT) {
            USB_RequestIndexI = 0U;
        }
        USB_RequestCountI++;
    }

    /* ---- 2) 执行请求 -> 响应入队 ------------------------------------
     * 响应队列满时先不处理（否则会覆盖还没发出去的响应）。 */
    while ((USB_RequestCountI != USB_RequestCountO) &&
           ((uint8_t)(USB_ResponseCountI - USB_ResponseCountO) != DAP_PACKET_COUNT)) {
        /* DAP_QueueCommands 连发优化：把连续的 QueueCommands 就地改成
         * ExecuteCommands，DAP_ExecuteCommand 会一次执行整串。 */
        n = USB_RequestIndexO;
        while (USB_Request[n][0] == ID_DAP_QueueCommands) {
            USB_Request[n][0] = ID_DAP_ExecuteCommands;
            n = (uint8_t)(n + 1U);
            if (n == DAP_PACKET_COUNT) {
                n = 0U;
            }
            if (n == USB_RequestIndexI) {
                break;
            }
        }

        /* 执行期间暂停 USB 中断：DAP_TransferBlock 是最深的调用链
         * （ProcessCommand->TransferBlock->SWD_Transfer->TransferSlow），
         * USB ISR 再抢一层会把 IRAM 栈打穿。 */
        usb_dev_irq_suspend();
        n = (uint8_t)DAP_ExecuteCommand(USB_Request[USB_RequestIndexO],
                                        USB_Response[USB_ResponseIndexI]);
        usb_dev_irq_resume();
        if (n > DAP_PACKET_SIZE) {
            n = DAP_PACKET_SIZE; /* 防御：响应绝不超过一包，避免越界 */
        }
        USB_RespSize[USB_ResponseIndexI] = n;

        USB_RequestIndexO = (uint8_t)(USB_RequestIndexO + 1U);
        if (USB_RequestIndexO == DAP_PACKET_COUNT) {
            USB_RequestIndexO = 0U;
        }
        USB_RequestCountO++;

        USB_ResponseIndexI = (uint8_t)(USB_ResponseIndexI + 1U);
        if (USB_ResponseIndexI == DAP_PACKET_COUNT) {
            USB_ResponseIndexI = 0U;
        }
        USB_ResponseCountI++;
    }

    /* ---- 3) 响应队列 -> EP2 IN --------------------------------------
     * 每轮主循环最多发一包；EP2 忙（上一包没被取走）就等下一轮。 */
    if ((usb_ep_in_busy(DAP_IN_EP) == 0u) &&
        (USB_ResponseCountI != USB_ResponseCountO)) {
        n = USB_ResponseIndexO;
        if (usb_ep_in_send(DAP_IN_EP, USB_Response[n], USB_RespSize[n]) == 0) {
            USB_ResponseIndexO = (uint8_t)(USB_ResponseIndexO + 1U);
            if (USB_ResponseIndexO == DAP_PACKET_COUNT) {
                USB_ResponseIndexO = 0U;
            }
            USB_ResponseCountO++;
        }
    }
}

/*==========================================================================
 * 5. LED 维护
 *========================================================================*/

void chry_dap_led_update(void)
{
    /* LED_DAP 由 DAP_HostStatus(CONNECTED) 直接在 DAP_config.h 里控制；
     * LED_UART 用作 CDC 串口活动指示。 */
#if DAP_VARIANT_CDC
    cdc_bridge_led_update();
#endif
}

int main(void)
{
    P_SW2 |= 0x80; /* EAXFR */

    board_init();

    cdc_bridge_init(); /* 非 CDC 目标里是空宏 */

    chry_dap_init();   /* DAP_Setup + 应用队列（不碰 USB 硬件） */

    usb_dev_init();    /* USB 硬件初始化 + EUSB，函数末尾不置 EA */

    EA = 1; /* USB ISR / UART2 ISR 从这一刻开始服务 */

    /* 看门狗：主循环卡死（例如 SWD 路径异常）时 ~1.1s 后自动复位，USB 会重新
     * 枚举，避免出现"设备在但所有命令都超时"的状态。超时选 PS=128 →
     * T = 393216*128 / 45.1584MHz ≈ 1.1s；不启用 IDLE 模式（本工程不进入 idle）。 */
    WDT_CONTR = 0x20u | 0x10u | 0x06u; /* EN_WDT | CLR_WDT | PS=128 */

    for (;;) {
        WDT_CONTR |= 0x10u; /* CLR_WDT：喂狗 */
        /* DAP 命令处理（轮询端点） */
        chry_dap_handle();

        /* CDC <-> UART2 搬运；非 CDC 目标是空宏 */
        cdc_bridge_poll();

        /* LED 维护 */
        chry_dap_led_update();
    }
}
