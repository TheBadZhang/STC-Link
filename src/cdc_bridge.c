/*
 * STC-Link —— CDC ACM <-> UART2 桥（仅 DAP_VARIANT_CDC 目标）
 *
 * 功能：
 *   USB CDC 数据接口（EP4 OUT / EP5 IN）<-> 目标侧 UART2（P1.0 RxD2 / P1.1 TxD2）
 *   流控：DTR = P3.5、RTS = P3.3（低有效）
 *   通知：SERIAL_STATE（DCD/DSR 跟 DTR 走）
 *
 * 实现要点
 * ========
 *   - 类请求由设备栈直接调用本文件的 cdc_bridge_class_setup()；环形缓冲就是
 *     两个 8 位索引的 128B 环（8 位索引在 8051 上天然原子，中断和主循环各
 *     读写一头不会撕裂）。
 *   - 没有 512B×2 的 32 位指针环：USB OUT 包在"UART 发送环放得下整包"时才
 *     取走并 ACK，放不下就不取（硬件 NAK = 背压），不再需要中间大环。
 *   - 没有端点回调：数据搬运全在主循环 cdc_bridge_poll() 里轮询。
 *
 * 并发模型（8051 上最重要的一节）
 * =============================
 *   - UART2 收发环用 uint8_t 索引：8 位读写在 8051 上原子。
 *   - 波特率换算有 32 位除法：__divulong 不可重入，而且改 Timer2 会长时间
 *     占中断上下文 → 只能在主循环做（SET_LINE_CODING 只置 pending 标志）。
 *   - USB 端点 API 内部自己关 USB 中断，这里不需要再加锁。
 */

#include "cdc_bridge.h"

#if DAP_VARIANT_CDC

#include <string.h>

#include "board.h"

#define CDC_NOTIFY_SERIAL_STATE 0x20u /* SERIAL_STATE 通知的 bNotification */
#define LINE_CODING_LEN         7u

/*==========================================================================
 * 1. 缓冲区与状态
 *========================================================================*/

/* ---- UART2 收发环（中断/主循环共享：8 位索引，2 的幂） ---- */
#define UART_RING_SIZE 128u
#define UART_RING_MASK (UART_RING_SIZE - 1u)

static __xdata uint8_t uart_rx_buf[UART_RING_SIZE];
static volatile uint8_t uart_rx_head; /* UART2 中断写 */
static volatile uint8_t uart_rx_tail; /* 主循环读 */

static __xdata uint8_t uart_tx_buf[UART_RING_SIZE];
static volatile uint8_t uart_tx_head; /* 主循环写 */
static volatile uint8_t uart_tx_tail; /* UART2 中断读 */
static volatile uint8_t uart_tx_busy; /* 1 = S2BUF 里有字节在发/待发 */

static volatile uint8_t uart_rx_lost;  /* RX 环满丢弃的字节数（饱和；上机排查丢字节用） */
static volatile uint8_t uart_activity; /* LED_UART 活动标记 */

/* ---- CDC 类状态（SET 只在 USB 中断里写，主循环读） ---- */
static __xdata uint8_t line_coding[LINE_CODING_LEN];
static volatile uint8_t pending_line_coding; /* 主循环把 line coding 应用到 UART2 */
static volatile uint8_t pending_line_state;
static volatile uint8_t line_state; /* bit0 = DTR, bit1 = RTS */
static volatile uint8_t pending_notify;

/* ---- USB 侧 staging ---- */
static __xdata uint8_t cdc_out_stage[USB_EP_MPS]; /* EP4 取下来的包（直送 UART2） */
static __xdata uint8_t cdc_in_stage[USB_EP_MPS];  /* 待通过 EP5 发出的包 */
static uint8_t cdc_in_len;                        /* staging 里待发字节数 */
static uint8_t cdc_in_zlp;                        /* 上一包正好 64B：环空后补 ZLP */
static __xdata uint8_t notify_buf[10];

/*==========================================================================
 * 2. UART2（P1.0 RxD2 / P1.1 TxD2，Timer2 做波特率发生器）
 *========================================================================*/

/**
 * 设置 UART2 波特率。只能在主循环调用（有 32 位除法，__divulong 不可重入）。
 * 主频无关（按 MAIN_Fosc 换算）、Timer2 1T 模式：baud = Fosc / 4 / (65536 - reload)。
 */
static void uart2_set_baud(uint32_t baud)
{
    uint32_t j;
    uint16_t reload;

    if (baud == 0UL) {
        baud = 115200UL; /* 主机 SET_LINE_CODING 传 0：回落到默认值，别把除数当 0 */
    }

    j = (MAIN_Fosc / 4UL) / baud;
    if (j == 0UL) {
        j = 1UL;
    }
    if (j > 65535UL) {
        j = 65535UL;
    }
    reload = (uint16_t)(65536UL - j);

    AUXR &= (uint8_t)~0x10u; /* 停 Timer2 再改重装值 */
    T2H = (uint8_t)(reload >> 8);
    T2L = (uint8_t)reload;
    AUXR &= (uint8_t)~0x08u; /* Timer2 作定时器（不是时钟输出） */
    AUXR |= 0x04u;           /* 1T 模式 */
    IE2 &= (uint8_t)~0x04u;  /* 不用 Timer2 溢出中断 */
    AUXR |= 0x10u;           /* 启动 Timer2 */
}

static void uart2_init(void)
{
    /* P1.1（TxD2）推挽输出，P1.0（RxD2）准双向输入（锁存 1） */
    P11 = 1;
    P1M0 |= 0x02u;
    P1M1 &= (uint8_t)~0x02u;
    P10 = 1;
    P1M0 &= (uint8_t)~0x01u;
    P1M1 &= (uint8_t)~0x01u;

    /* 选 UART2 引脚组：P_SW2.0 = 0 -> P1.0/P1.1（=1 是 P4.6/P4.7）。
     * P_SW2.7（EAXFR）必须保留 —— 这里只清 bit0。 */
    P_SW2 &= (uint8_t)0xFEu;

    S2CON = 0x10u; /* 8 位 UART 模式 + 允许接收（REN2=1），TI2/RI2 清 0 */
    uart2_set_baud(115200UL);

    /* 中断优先级：UART2 与 USB 同级（0），不允许嵌套 —— IRAM 栈只有 ~220B，
     * 嵌套会把最坏栈深度翻倍。 */
    IP2H &= (uint8_t)~0x81u;
    IP2 &= (uint8_t)~0x81u;

    IE2 |= 0x01u; /* ES2：UART2 中断使能 */
}

/**
 * UART2 中断：只做字节搬运 + 置 LED 活动标记。
 *
 * 注意：本函数用 STC_ISR 定义，向量跳转由 main.c 里的
 * `STC_ISR(uart2_isr, UART2_VECTOR);` 声明生成（SDCC 只在含 main 的 TU
 * 生成中断向量表，见 main.c 注释）。
 */
STC_ISR(uart2_isr, UART2_VECTOR)
{
    uint8_t c;
    uint8_t n;

    if (S2CON & 0x01u) { /* RI2：收到一个字节 */
        S2CON &= (uint8_t)~0x01u;
        c = S2BUF;

        n = (uint8_t)((uart_rx_head + 1u) & UART_RING_MASK);
        if (n != uart_rx_tail) {
            uart_rx_buf[uart_rx_head] = c;
            uart_rx_head = n;
        } else if (uart_rx_lost != 0xFFu) {
            uart_rx_lost++; /* 环满：丢字节（主机侧会看到数据缺口） */
        }
        uart_activity = 1u;
    }

    if (S2CON & 0x02u) { /* TI2：上一个字节移出，装下一个 */
        S2CON &= (uint8_t)~0x02u;
        n = uart_tx_tail;
        if (n != uart_tx_head) {
            S2BUF = uart_tx_buf[n];
            uart_tx_tail = (uint8_t)((n + 1u) & UART_RING_MASK);
        } else {
            uart_tx_busy = 0u; /* 发完了 */
        }
        uart_activity = 1u;
    }
}

static uint8_t uart_tx_free(void)
{
    /* 环按 128 取模（不能按 256！否则 head 超过 128 后会写穿 uart_tx_buf）。 */
    uint8_t used = (uint8_t)((uint8_t)(uart_tx_head - uart_tx_tail) & UART_RING_MASK);

    return (uint8_t)(UART_RING_MASK - used);
}

static uint8_t uart_tx_push(const uint8_t *buf, uint8_t n)
{
    uint8_t head = uart_tx_head;
    uint8_t i;

    if (n > uart_tx_free()) {
        return 0u;
    }
    for (i = 0u; i < n; i++) {
        uart_tx_buf[head] = buf[i];
        head = (uint8_t)((head + 1u) & UART_RING_MASK);
    }
    uart_tx_head = head;

    if ((n != 0u) && (uart_tx_busy == 0u)) {
        /* 软件置 TI2 把中断叫起来装第一个字节（此时 S2BUF 里没有在发的字节） */
        uart_tx_busy = 1u;
        S2CON |= 0x02u;
    }
    return n;
}

static uint8_t uart_rx_avail(void)
{
    return (uint8_t)((uint8_t)(uart_rx_head - uart_rx_tail) & UART_RING_MASK);
}

static uint8_t uart_rx_pop(uint8_t *buf, uint8_t n)
{
    uint8_t tail = uart_rx_tail;
    uint8_t i;

    for (i = 0u; i < n; i++) {
        buf[i] = uart_rx_buf[tail];
        tail = (uint8_t)((tail + 1u) & UART_RING_MASK);
    }
    uart_rx_tail = tail;
    return n;
}

/*==========================================================================
 * 3. CDC 类请求（USB 中断上下文，设备栈直接调用）
 *========================================================================*/

int8_t cdc_bridge_class_setup(const struct usb_setup_packet *setup,
                              const uint8_t *out_data, uint8_t out_len,
                              const uint8_t **in_data, uint16_t *in_len)
{
    uint8_t bm = setup->bmRequestType;

    *in_data = 0;
    *in_len = 0u;

    /* 只答 CDC 通信控制接口（接口 1）上的类请求：
     *   bmRequestType 0x21 = class/interface/OUT，0xA1 = class/interface/IN。
     * 其它接收者/接口一律 STALL（接口 0 是 vendor，接口 2 是数据接口）。 */
    if ((setup->wIndex & 0x00FFu) != CDC_CTRL_INTF_NUM) {
        return -1;
    }

    switch (setup->bRequest) {
    case 0x20u: /* SET_LINE_CODING：7 字节数据阶段已经收在 out_data 里 */
        if ((bm != 0x21u) || (out_len != LINE_CODING_LEN)) {
            return -1;
        }
        memcpy(line_coding, out_data, LINE_CODING_LEN);
        pending_line_coding = 1u; /* 真正改波特率在主循环（除法不能进中断） */
        return 0;

    case 0x21u: /* GET_LINE_CODING */
        if (bm != 0xA1u) {
            return -1;
        }
        *in_data = line_coding;
        *in_len = LINE_CODING_LEN;
        return 0;

    case 0x22u: /* SET_CONTROL_LINE_STATE：wValue bit0 = DTR，bit1 = RTS */
        if (bm != 0x21u) {
            return -1;
        }
        line_state = (uint8_t)(setup->wValue & 0x03u);
        pending_line_state = 1u; /* 改引脚/发通知在主循环 */
        return 0;

    case 0x23u: /* SEND_BREAK：接受但不动作（STALL 会让某些主机反复重试） */
        return (bm == 0x21u) ? 0 : -1;

    default:
        return -1;
    }
}

/*==========================================================================
 * 4. 会话复位 / 主循环
 *========================================================================*/

static void cdc_apply_line_coding(void)
{
    uint32_t baud;

    /* STC8H 串口只支持 8N1：主机给 7 位或奇偶校验时忽略格式、只跟波特率 */
    baud = (uint32_t)line_coding[0] |
           ((uint32_t)line_coding[1] << 8) |
           ((uint32_t)line_coding[2] << 16) |
           ((uint32_t)line_coding[3] << 24);
    if (baud != 0UL) {
        uart2_set_baud(baud);
    }
}

void cdc_bridge_on_reset(void)
{
    /* 只在主循环（dap_poll_config）里调用，可以直接动环和引脚 */
    uart_tx_head = 0u;
    uart_tx_tail = 0u;
    uart_tx_busy = 0u;
    uart_rx_head = 0u;
    uart_rx_tail = 0u;

    pending_line_coding = 0u;
    pending_line_state = 0u;
    pending_notify = 0u;
    line_state = 0u;
    cdc_in_len = 0u;
    cdc_in_zlp = 0u;

    PIN_DTR = 1;
    PIN_RTS = 1;
}

void cdc_bridge_on_configured(void)
{
    PIN_DTR = (line_state & 0x01u) ? 0 : 1;
    PIN_RTS = (line_state & 0x02u) ? 0 : 1;
}

/* 发 SERIAL_STATE 通知（DCD/DSR 跟 DTR 走：传统虚拟串口的做法） */
static void cdc_send_notify(void)
{
    uint8_t state = (line_state & 0x01u) ? 0x03u : 0x00u;

    notify_buf[0] = 0xA1u; /* bmRequestType: class, interface, IN */
    notify_buf[1] = CDC_NOTIFY_SERIAL_STATE;
    notify_buf[2] = 0x00u;
    notify_buf[3] = 0x00u; /* wValue = 0 */
    notify_buf[4] = (uint8_t)CDC_CTRL_INTF_NUM;
    notify_buf[5] = 0x00u; /* wIndex = 控制接口 */
    notify_buf[6] = 0x02u;
    notify_buf[7] = 0x00u; /* wLength = 2 */
    notify_buf[8] = state;
    notify_buf[9] = 0x00u;

    pending_notify = 0u;
    (void)usb_ep_in_send(CDC_INT_EP, notify_buf, sizeof(notify_buf));
}

void cdc_bridge_poll(void)
{
    uint8_t n;

    /* 会话状态（环、pending 标志、引脚）由 main.c 的 dap_poll_config 在
     * usb_dev_configured() 变化时通过 cdc_bridge_on_reset/on_configured 复位。 */
    if (usb_dev_configured() == 0u) {
        return;
    }

    /* ---- 1) SET_LINE_CODING -> 真正改 UART2 波特率（不进中断） ---- */
    if (pending_line_coding != 0u) {
        pending_line_coding = 0u;
        cdc_apply_line_coding();
    }

    /* ---- 2) SET_CONTROL_LINE_STATE -> DTR/RTS 引脚 + 一次 SERIAL_STATE ---- */
    if (pending_line_state != 0u) {
        pending_line_state = 0u;
        PIN_DTR = (line_state & 0x01u) ? 0 : 1;
        PIN_RTS = (line_state & 0x02u) ? 0 : 1;
        pending_notify = 1u;
    }

    /* ---- 3) 主机 -> 目标 ---- */
    /* 放得下整包才 ACK，否则保持 NAK（背压）。零长度包必须取走并 ACK，
     * 否则 OPRDY 一直挂着，端点就再也不响应了。 */
    n = usb_ep_out_count(CDC_OUT_EP);
    if (n == 0u) {
        (void)usb_ep_out_fetch(CDC_OUT_EP, cdc_out_stage);
    } else if ((n != USB_EP_NO_PACKET) && (uart_tx_free() >= n)) {
        n = usb_ep_out_fetch(CDC_OUT_EP, cdc_out_stage);
        (void)uart_tx_push(cdc_out_stage, n);
    }

    /* ---- 4) 目标 -> 主机：一次一包，EP5 空闲才发 ---- */
    if (usb_ep_in_busy(CDC_IN_EP) == 0u) {
        if (cdc_in_zlp != 0u) {
            /* 上一包正好 64B 且已经没有后续数据：补零长度包收尾，
             * 让主机立刻把数据交给应用程序（Windows usbser 的行为）。 */
            cdc_in_zlp = 0u;
            if (usb_ep_in_send(CDC_IN_EP, cdc_in_stage, 0u) != 0) {
                cdc_in_zlp = 1u;
            }
        } else if (cdc_in_len != 0u) {
            if (usb_ep_in_send(CDC_IN_EP, cdc_in_stage, cdc_in_len) == 0) {
                cdc_in_len = 0u;
            }
        } else {
            n = uart_rx_avail();
            if (n != 0u) {
                if (n > USB_EP_MPS) {
                    n = (uint8_t)USB_EP_MPS;
                }
                n = uart_rx_pop(cdc_in_stage, n);
                if (usb_ep_in_send(CDC_IN_EP, cdc_in_stage, n) == 0) {
                    /* 整包且环已空：下一轮补 ZLP */
                    if ((n == USB_EP_MPS) && (uart_rx_avail() == 0u)) {
                        cdc_in_zlp = 1u;
                    }
                } else {
                    /* 端点忙（理论上刚判过不忙）：数据还在 staging，下一轮重发 */
                    cdc_in_len = n;
                }
            }
        }
    }

    /* ---- 5) 通知端点 ---- */
    if ((pending_notify != 0u) && (usb_ep_in_busy(CDC_INT_EP) == 0u)) {
        cdc_send_notify();
    }
}

/*==========================================================================
 * 5. 初始化与 LED
 *========================================================================*/

void cdc_bridge_init(void)
{
    /* 主机还没 SET_LINE_CODING 时 GET_LINE_CODING 也要返回一个合理值：
     * 115200 8N1（dwDTERate 小端） */
    line_coding[0] = 0x00u;
    line_coding[1] = 0xC2u;
    line_coding[2] = 0x01u;
    line_coding[3] = 0x00u;
    line_coding[4] = 0x00u; /* 1 stop bit */
    line_coding[5] = 0x00u; /* no parity */
    line_coding[6] = 0x08u; /* 8 data bits */

    uart_rx_lost = 0u;
    uart_activity = 0u;
    cdc_bridge_on_reset();

    uart2_init();
}

void cdc_bridge_led_update(void)
{
    static uint16_t led_hold = 0u;

    if (uart_activity != 0u) {
        uart_activity = 0u;
        led_hold = 3000u; /* 主循环约 3000 轮 ≈ 数毫秒的可见闪烁 */
    }

    if (led_hold != 0u) {
        led_hold--;
        LED_ON(PIN_LED_UART);
    } else {
        LED_OFF(PIN_LED_UART);
    }
}

#endif /* DAP_VARIANT_CDC */
