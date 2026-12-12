/*
 * STC-Link —— STC8H8K64U USB 设备栈（专用实现，无移植层、无回调）
 *
 * 只服务 STC8H8K64U 的 USB 设备控制器，一个 .c 就是一个完整协议栈：
 *
 *   特性         本实现
 *   ------------ --------------------------------------
 *   回调         0 个（全部直接调用应用提供的普通函数）
 *   EP0 缓冲     3 个指针 + 16B 控制写缓冲
 *   端点状态     静态端点表 + 轮询寄存器
 *   数据搬运     ISR 只做 EP0；数据端点由主循环轮询 FIFO
 *
 * 硬件事实（已上机验证过的写法）
 * ====================================================================
 *   - 所有 USB 寄存器经 USBADR/USBDAT 间址：写地址（bit7=1 读）→ 等 BUSY
 *     撤销 → 读写 USBDAT。BUSY 等待带超时护栏，避免 SIE 异常时整机卡死。
 *   - EP0..EP5 每个端点号只有一组 IN/OUT 寄存器（INDEX 选择端点号），
 *     INCSR2.MODE 决定该端点 FIFO 用于 IN 还是 OUT。
 *   - INMAXP/OUTMAXP 的单位是 8 字节（64B 写 8）。
 *   - INTRUSB / INTRIN1 / INTROUT1 都是"读一次清全部标志"，所以中断里
 *     每个寄存器只读一次，读到的值就是本轮事件集合。
 *   - 中断里只做：总线复位、EP0 控制传输、清标志。数据端点的 64B 搬运
 *     全部放在主循环（轮询 OPRDY/IPRDY），这样 ISR 的栈深度只有几层。
 *
 * 端点分配（由应用 usb_desc.c 的 usb_dev_ep_cfg[] 给出，本文件不含端点号）
 * ======================================================================
 *   EP0 控制传输（本文件固定 64B 双向）
 *   EP1..EP5 任意方向/包长，SET_CONFIGURATION 时按表写寄存器
 */

#include <string.h>

#include "stc_usb_dev.h"

/*==========================================================================
 * 1. 常量 / 状态
 *========================================================================*/

/* EP0 状态机 */
#define EP0_IDLE 0u /* 等下一个 SETUP */
#define EP0_IN   1u /* 已装好一包 IN 数据，等主机取走 */
#define EP0_OUT  2u /* 数据 OUT 阶段，等主机发数据 */

/* EP0 IN 数据来源 */
#define SRC_CODE 0u /* 描述符（code 空间） */
#define SRC_GEN  1u /* 通用指针（xdata：line coding / GET_STATUS 等） */
#define SRC_STR  2u /* ASCII 字符串，逐字节转 UTF-16LE */

/* 控制写数据缓冲：本设备只有一个 7 字节的 SET_LINE_CODING，16B 足够。 */
#define EP0_OUT_BUF_SIZE 16u

/* EP0 状态 */
static uint8_t s_stage;        /* EP0_xxx */
static uint8_t s_mode;         /* SRC_xxx */
static const __code uint8_t *s_cptr; /* SRC_CODE 的读指针 */
static const uint8_t *s_gptr;        /* SRC_GEN / SRC_STR 的读指针 */
static uint16_t s_ep0_rem;     /* 还差多少字节没发给主机 */
static uint16_t s_str_total;   /* 字符串描述符总长（含 2B 头） */
static uint16_t s_str_pos;     /* 字符串描述符已发到第几字节 */
static uint8_t s_ep0_zlp;      /* 1 = 数据结构刚好 64 整数倍，结尾要补 ZLP */
static uint8_t s_out_pos;      /* 控制写已收字节数 */
static uint8_t s_out_len;      /* 控制写本包期望字节数 */
static uint8_t s_out_buf[EP0_OUT_BUF_SIZE];

/* SETUP 包：原始 8 字节 + 解析后的结构体（给应用 class 钩子看） */
static uint8_t s_setup_raw[8];
static struct usb_setup_packet s_req;

/* 设备 / 端点状态。s_cfg 在 USB 中断里写、主循环里读，必须 volatile。 */
static volatile uint8_t s_cfg;  /* 0 = 未配置；1 = 已 SET_CONFIGURATION */
static uint8_t s_in_mask;       /* 已打开的 IN 端点位图（bit = 端点号） */
static uint8_t s_out_mask;      /* 已打开的 OUT 端点位图 */
static uint8_t s_in_mps[6];     /* IN 端点包长（usb_ep_in_send 的长度上限） */
static uint8_t s_eusb_saved;

/* 主循环可能长时间关 USB 中断（DAP 命令层），用这个保存原状态 */
static uint8_t s_suspend_saved;

/*==========================================================================
 * 2. 间址寄存器访问
 *========================================================================*/

static uint8_t reg_wait(void)
{
    uint8_t n = 0u;

    while (USBADR & 0x80u) {
        n++;
        if (n == 0u) {
            return 0u; /* 256 次仍未释放 BUSY：放弃本次访问 */
        }
    }
    return 1u;
}

static uint8_t reg_rd(uint8_t addr)
{
    if (reg_wait() == 0u) {
        return 0u;
    }
    USBADR = (uint8_t)(addr | 0x80u);
    if (reg_wait() == 0u) {
        return 0u;
    }
    return USBDAT;
}

static void reg_wr(uint8_t addr, uint8_t val)
{
    if (reg_wait() == 0u) {
        return;
    }
    USBADR = (uint8_t)(addr & 0x7Fu);
    USBDAT = val;
}

/* 关 USB 中断（只关 IE2.7，保留 EA / UART2），返回值给 unlock 用 */
static uint8_t usb_lock(void)
{
    uint8_t s = (uint8_t)(IE2 & 0x80u);

    IE2 &= (uint8_t)0x7Fu;
    return s;
}

static void usb_unlock(uint8_t s)
{
    if (s != 0u) {
        IE2 |= 0x80u;
    }
}

/*==========================================================================
 * 3. 端点配置（静态表 -> 硬件）
 *
 * SET_CONFIGURATION / 总线复位时唯一需要做的事：按 usb_dev_ep_cfg[] 把
 * 方向、包长、数据翻转、FIFO 写一遍。没有描述符解析。
 *========================================================================*/

static void ep_setup_all(uint8_t full)
{
    const usb_ep_cfg_t *p;
    uint8_t in_mask = 0u;
    uint8_t out_mask = 0u;

    for (p = usb_dev_ep_cfg; p->addr != 0u; p++) {
        uint8_t num = (uint8_t)(p->addr & 0x07u);

        reg_wr(INDEX, num);
        if (p->addr & 0x80u) { /* IN 端点 */
            in_mask |= (uint8_t)(1u << num);
            s_in_mps[num] = p->mps;
            reg_wr(INCSR2, INMODEIN);
            if (full != 0u) {
                reg_wr(INMAXP, (uint8_t)(p->mps / 8u));
            }
            reg_wr(INCSR1, INCLRDT | INFLUSH); /* 清数据翻转 + 冲 FIFO */
        } else { /* OUT 端点 */
            out_mask |= (uint8_t)(1u << num);
            reg_wr(INCSR2, INMODEOUT);
            if (full != 0u) {
                reg_wr(OUTMAXP, (uint8_t)(p->mps / 8u));
            }
            reg_wr(OUTCSR1, OUTCLRDT | OUTFLUSH);
            reg_wr(OUTCSR2, 0x00u);
        }
    }
    reg_wr(INDEX, 0x00u);
    s_in_mask = in_mask;
    s_out_mask = out_mask;
}

static void usb_set_config(uint8_t cfg)
{
    uint8_t s = usb_lock();

    s_cfg = cfg;
    ep_setup_all(cfg);
    usb_unlock(s);
}

/*==========================================================================
 * 4. EP0 控制传输
 *========================================================================*/

static void ep0_stall(void)
{
    reg_wr(CSR0, SOPRDY | SDSTL);
    s_stage = EP0_IDLE;
    s_ep0_zlp = 0u;
}

static void ep0_status(void)
{
    /* 无数据阶段的请求：清 SETUP 的 OPRDY 并置 DATEND，硬件自动完成状态阶段。 */
    reg_wr(CSR0, SOPRDY | DATEND);
    s_stage = EP0_IDLE;
    s_ep0_zlp = 0u;
}

/* 发送（或补发）EP0 IN 数据的一包。 */
static void ep0_send(void)
{
    uint8_t n;
    uint8_t i;
    uint8_t ctrl;

    if (s_ep0_rem == 0u) {
        if (s_ep0_zlp != 0u) {
            /* 数据长度是 64 的整数倍、主机 wLength 更长：补零长度包收尾。
             * 手册 DATEND 情形 2：零长度包写 IPRDY 同时写 DATEND。 */
            s_ep0_zlp = 0u;
            reg_wr(CSR0, IPRDY | DATEND);
        }
        s_stage = EP0_IDLE;
        return;
    }

    n = (s_ep0_rem > USB_EP_MPS) ? (uint8_t)USB_EP_MPS : (uint8_t)s_ep0_rem;

    if (s_mode == SRC_CODE) {
        for (i = 0u; i < n; i++) {
            reg_wr(FIFO0, s_cptr[i]);
        }
        s_cptr += n;
    } else if (s_mode == SRC_GEN) {
        for (i = 0u; i < n; i++) {
            reg_wr(FIFO0, s_gptr[i]);
        }
        s_gptr += n;
    } else { /* SRC_STR：ASCII -> UTF-16LE */
        uint16_t j = s_str_pos;

        for (i = 0u; i < n; i++, j++) {
            uint8_t v;

            if (j == 0u) {
                v = (uint8_t)s_str_total; /* bLength */
            } else if (j == 1u) {
                v = 0x03u; /* bDescriptorType = STRING */
            } else if ((j & 1u) != 0u) {
                v = 0x00u; /* UTF-16 高字节 */
            } else {
                v = (uint8_t)s_gptr[(j - 2u) >> 1];
            }
            reg_wr(FIFO0, v);
        }
        s_str_pos = j;
    }

    s_ep0_rem = (uint16_t)(s_ep0_rem - n);

    ctrl = IPRDY;
    if ((s_ep0_rem == 0u) && (s_ep0_zlp == 0u)) {
        /* 本包是最后一个数据包（即使正好 64B 也可以直接置 DATEND：
         * 是否需要补 ZLP 在上面就已知，不像通用栈那样要等下一次调用才敢判定）。
         * 置 DATEND 后硬件会自动完成状态阶段，状态机必须立刻回 IDLE：
         * 否则下一个 SETUP 的 OPRDY 可能和"IN 包被取走"合并进同一次中断，
         * EP0_IN 分支只看 IPRDY，会把那个 SETUP 漏掉（等主机超时/总线复位）。 */
        ctrl |= DATEND;
        s_stage = EP0_IDLE;
    } else {
        s_stage = EP0_IN;
    }
    reg_wr(CSR0, ctrl);
}

static void ep0_start_code(const __code uint8_t *p, uint16_t len)
{
    uint16_t wl = s_req.wLength;

    if (wl == 0u) {
        /* 主机用 wLength = 0 探测描述符：没有数据阶段，直接状态阶段 */
        ep0_status();
        return;
    }
    if (len > wl) {
        len = wl;
    }
    s_mode = SRC_CODE;
    s_cptr = p;
    s_gptr = 0;
    s_ep0_rem = len;
    s_ep0_zlp = (uint8_t)((len < wl) && ((len & (USB_EP_MPS - 1u)) == 0u) ? 1u : 0u);
    reg_wr(CSR0, SOPRDY); /* 先 ACK SETUP（复位 EP0 FIFO 写指针），再装数据 */
    ep0_send();
}

static void ep0_start_gen(const uint8_t *p, uint16_t len)
{
    uint16_t wl = s_req.wLength;

    if (wl == 0u) {
        ep0_status();
        return;
    }
    if (len > wl) {
        len = wl;
    }
    s_mode = SRC_GEN;
    s_gptr = p;
    s_cptr = 0;
    s_ep0_rem = len;
    s_ep0_zlp = (uint8_t)((len < wl) && ((len & (USB_EP_MPS - 1u)) == 0u) ? 1u : 0u);
    reg_wr(CSR0, SOPRDY);
    ep0_send();
}

static void ep0_start_string(uint8_t index)
{
    const char *str;
    uint16_t wl = s_req.wLength;
    uint16_t total;
    uint16_t len;

    str = usb_app_string(index);
    if (str == 0) {
        ep0_stall();
        return;
    }
    total = (uint16_t)(2u + 2u * (uint16_t)strlen(str));
    if (total > 255u) {
        ep0_stall(); /* bLength 只有 1 字节：USB 字符串描述符最长 255B */
        return;
    }
    if (wl == 0u) {
        ep0_status();
        return;
    }
    len = (total > wl) ? wl : total;

    s_mode = SRC_STR;
    s_gptr = (const uint8_t *)str;
    s_str_total = total;
    s_str_pos = 0u;
    s_ep0_rem = len;
    s_ep0_zlp = (uint8_t)((len < wl) && ((len & (USB_EP_MPS - 1u)) == 0u) ? 1u : 0u);
    reg_wr(CSR0, SOPRDY);
    ep0_send();
}

/* 控制写（主机 -> 设备）数据阶段：登记期望长度并 ACK SETUP。 */
static void ep0_start_out(uint16_t len)
{
    if (len > EP0_OUT_BUF_SIZE) {
        ep0_stall(); /* 本设备没有更长的控制写请求 */
        return;
    }
    s_out_len = (uint8_t)len;
    s_out_pos = 0u;
    s_stage = EP0_OUT;
    reg_wr(CSR0, SOPRDY);
}

/* 类请求：直接调用应用提供的普通函数（没有函数指针）。 */
static void ep0_class(uint8_t have_out, uint8_t out_len)
{
    const uint8_t *p = 0;
    uint16_t len = 0u;

    if (usb_app_class_setup(&s_req, have_out ? s_out_buf : (const uint8_t *)0,
                            out_len, &p, &len) != 0) {
        if (have_out == 0u) {
            ep0_stall();
        }
        /* 控制写：最后一个 OUT 数据包已经用 SOPRDY|DATEND ACK 过，状态阶段由
         * 硬件自动完成 —— 此时再写 CSR0（STALL 或 IPRDY）都会破坏它，直接丢弃。 */
        return;
    }
    if (have_out != 0u) {
        /* 控制写的方向固定（bmRequestType.bit7 = 0），不存在 IN 数据阶段 */
        return;
    }
    if (len != 0u) {
        ep0_start_gen(p, len);
        return;
    }
    ep0_status();
}

/* 自定义请求：只有 Microsoft OS 描述符（WinUSB 免驱绑定）。 */
static void ep0_vendor(void)
{
    if (s_req.bRequest == 0x20u) { /* MS OS 2.0 的 vendor code（wIndex = 7） */
        ep0_start_code(usb_dev_msos2_desc, 170u);
        return;
    }
    ep0_stall();
}

/* 端点 halt 状态查询：返回 0/1；0xFF = 端点不存在 */
static uint8_t ep_halt(uint8_t num, uint8_t in)
{
    uint8_t csr;

    if ((num == 0u) || (num > 5u)) {
        return 0xFFu;
    }
    reg_wr(INDEX, num);
    if (in != 0u) {
        csr = reg_rd(INCSR1);
        reg_wr(INDEX, 0x00u);
        return (uint8_t)((csr & INSTSTL) ? 1u : 0u);
    }
    csr = reg_rd(OUTCSR1);
    reg_wr(INDEX, 0x00u);
    return (uint8_t)((csr & OUTSTSTL) ? 1u : 0u);
}

/* SET_FEATURE / CLEAR_FEATURE(ENDPOINT_HALT) */
static void ep_set_halt(uint8_t num, uint8_t in, uint8_t halt)
{
    uint8_t csr;

    if ((num == 0u) || (num > 5u)) {
        return;
    }
    reg_wr(INDEX, num);
    if (in != 0u) {
        csr = reg_rd(INCSR1);
        reg_wr(INCSR1, (uint8_t)(halt ? (csr | INSDSTL) : INCLRDT));
    } else {
        csr = reg_rd(OUTCSR1);
        reg_wr(OUTCSR1, (uint8_t)(halt ? (csr | OUTSDSTL) : OUTCLRDT));
    }
    reg_wr(INDEX, 0x00u);
}

/* 标准请求分发（USB 2.0 §9.4）。只实现本设备实际会收到的子集。 */
static void ep0_standard(void)
{
    uint8_t rcp = (uint8_t)(s_req.bmRequestType & 0x1Fu);

    switch (s_req.bRequest) {
    case 0x06u: { /* GET_DESCRIPTOR */
        uint8_t type = (uint8_t)(s_req.wValue >> 8);
        uint8_t index = (uint8_t)(s_req.wValue & 0x00FFu);

        if (type == 0x01u) { /* DEVICE */
            ep0_start_code(usb_dev_device_desc, 18u);
            return;
        }
        if (type == 0x02u) { /* CONFIGURATION：长度取自 wTotalLength */
            ep0_start_code(usb_dev_config_desc,
                           (uint16_t)(usb_dev_config_desc[2] |
                                      ((uint16_t)usb_dev_config_desc[3] << 8)));
            return;
        }
        if (type == 0x03u) { /* STRING */
            if (index == 0u) { /* LANGID：00 09 04 03（省掉一份 ASCII 表） */
                static const __code uint8_t langid[4] = {4u, 0x03u, 0x09u, 0x04u};
                ep0_start_code(langid, 4u);
                return;
            }
            ep0_start_string(index);
            return;
        }
        if (type == 0x0Fu) { /* BOS */
            ep0_start_code(usb_dev_bos_desc, 33u);
            return;
        }
        /* 栈不认识的描述符类型（典型：HID 报告描述符 0x22）交给应用钩子。
         * 应用返回 __code 常量数组并写 *len；返回 NULL 或长度 0 则落到下面
         * 的 ep0_stall()。这条路径没有函数指针，中断里直接调用普通函数。
         * 默认不编译（USB_DEV_EXTRA_DESC = 0）：DAP 镜像不需要额外描述符，
         * 且加钩子会改变镜像并把 lite 撑破 12 KiB 预算，见 stc_usb_dev.h §0。 */
#if USB_DEV_EXTRA_DESC
        {
            uint16_t elen = 0u;
            const __code uint8_t *extra = usb_app_extra_desc(type, index, &elen);

            if ((extra != 0) && (elen != 0u)) {
                ep0_start_code(extra, elen);
                return;
            }
        }
#endif
        break;
    }

    case 0x05u: /* SET_ADDRESS：写 FADDR，硬件在状态阶段结束后生效 */
        reg_wr(FADDR, (uint8_t)(s_req.wValue & 0x7Fu));
        ep0_status();
        return;

    case 0x09u: /* SET_CONFIGURATION */
        if (s_req.wValue > 1u) {
            break; /* 只声明了 1 个配置 */
        }
        usb_set_config((uint8_t)s_req.wValue);
        ep0_status();
        return;

    case 0x08u: /* GET_CONFIGURATION */
        s_out_buf[0] = s_cfg;
        ep0_start_gen(s_out_buf, 1u);
        return;

    case 0x00u: /* GET_STATUS */
        if (rcp == 0x02u) { /* endpoint */
            uint8_t h = ep_halt((uint8_t)(s_req.wIndex & 0x0Fu),
                                (uint8_t)(s_req.wIndex & 0x80u));

            if (h == 0xFFu) {
                break;
            }
            s_out_buf[0] = h;
        } else {
            s_out_buf[0] = 0u; /* 总线供电、不支持远端唤醒 */
        }
        s_out_buf[1] = 0u;
        ep0_start_gen(s_out_buf, 2u);
        return;

    case 0x01u: /* CLEAR_FEATURE */
    case 0x03u: /* SET_FEATURE */
        if ((rcp == 0x02u) && (s_req.wValue == 0x0000u)) { /* ENDPOINT_HALT */
            ep_set_halt((uint8_t)(s_req.wIndex & 0x0Fu),
                        (uint8_t)(s_req.wIndex & 0x80u),
                        (uint8_t)((s_req.bRequest == 0x03u) ? 1u : 0u));
            ep0_status();
            return;
        }
        if ((rcp == 0x00u) && (s_req.wValue == 0x0001u)) { /* 远端唤醒：接受，不动作 */
            ep0_status();
            return;
        }
        break;

    case 0x0Au: /* GET_INTERFACE */
        s_out_buf[0] = 0u;
        ep0_start_gen(s_out_buf, 1u);
        return;

    case 0x0Bu: /* SET_INTERFACE：只有 alt 0 */
        if (s_req.wValue == 0u) {
            ep0_status();
            return;
        }
        break;

    default:
        break;
    }
    ep0_stall();
}

static void ep0_parse(void)
{
    uint8_t rtype = (uint8_t)(s_req.bmRequestType & 0x60u);

    /* 控制写（bmRequestType.bit7 = 0 且 wLength != 0）：先收数据，收齐后再
     * 调一次类请求处理。本设备只有 CDC 的 SET_LINE_CODING 走这条路。 */
    if ((rtype == 0x20u) && ((s_req.bmRequestType & 0x80u) == 0u) &&
        (s_req.wLength != 0u)) {
        ep0_start_out(s_req.wLength);
        return;
    }

    switch (rtype) {
    case 0x00u:
        ep0_standard();
        return;
    case 0x20u:
        ep0_class(0u, 0u);
        return;
    case 0x40u:
        ep0_vendor();
        return;
    default:
        break;
    }
    ep0_stall();
}

static void ep0_isr(void)
{
    uint8_t csr = reg_rd(CSR0);

    /* STALL 已发出：STSTL 只读，必须软件写 0 清 */
    if (csr & STSTL) {
        reg_wr(CSR0, (uint8_t)(csr & (uint8_t)~STSTL));
    }
    /* Setup End：主机在当前传输写 DATEND 之前又发了新 SETUP（中止）。
     * STC8H 的坑：状态位是 CSR0.4(SUEND)，清它要写 1 到 CSR0.7(SSUEND)。 */
    if (csr & SUEND) {
        reg_wr(CSR0, (uint8_t)(csr | SSUEND));
        s_stage = EP0_IDLE;
        s_ep0_zlp = 0u;
        csr = reg_rd(CSR0); /* 重读：避免用清 SUEND 之前的旧 OPRDY/IPRDY 判断 */
    }

    switch (s_stage) {
    case EP0_IDLE:
        if (csr & OPRDY) {
            uint8_t i;

            /* EP0 在 IDLE 时收到的 OUT 包就是 SETUP 令牌（USB 2.0 §8.5.3）。
             * 固定读 8 字节（不按 COUNT0 判断，避免 SIE 还没更新 COUNT0 时
             * 把 SETUP 误判成杂散 OUT 包 —— 那会让枚举永久卡住）。 */
            for (i = 0u; i < 8u; i++) {
                s_setup_raw[i] = reg_rd(FIFO0);
            }
            s_req.bmRequestType = s_setup_raw[0];
            s_req.bRequest = s_setup_raw[1];
            s_req.wValue = (uint16_t)((uint16_t)s_setup_raw[2] |
                                      ((uint16_t)s_setup_raw[3] << 8));
            s_req.wIndex = (uint16_t)((uint16_t)s_setup_raw[4] |
                                      ((uint16_t)s_setup_raw[5] << 8));
            s_req.wLength = (uint16_t)((uint16_t)s_setup_raw[6] |
                                       ((uint16_t)s_setup_raw[7] << 8));
            ep0_parse();
        }
        break;

    case EP0_IN:
        if ((csr & IPRDY) == 0u) { /* 上一包已被主机取走 */
            ep0_send();
        }
        break;

    case EP0_OUT: {
        uint8_t n;
        uint8_t i;

        if ((csr & OPRDY) == 0u) {
            break;
        }
        n = (uint8_t)(reg_rd(COUNT0) & 0x7Fu);
        for (i = 0u; i < n; i++) {
            uint8_t v = reg_rd(FIFO0);

            if (s_out_pos < (uint8_t)EP0_OUT_BUF_SIZE) {
                s_out_buf[s_out_pos] = v;
                s_out_pos++;
            }
        }
        if (s_out_pos >= s_out_len) {
            /* 收到最后一个 OUT 包：DATEND 让硬件自动发 IN 状态阶段 */
            reg_wr(CSR0, SOPRDY | DATEND);
            s_stage = EP0_IDLE;
            ep0_class(1u, s_out_len);
        } else {
            reg_wr(CSR0, SOPRDY); /* ACK 本包，等下一包 */
        }
        break;
    }

    default:
        s_stage = EP0_IDLE;
        break;
    }
}

/*==========================================================================
 * 5. 总线复位 / 数据端点（主循环轮询）
 *========================================================================*/

static void usb_bus_reset(void)
{
    uint8_t s;

    s_cfg = 0u;
    s_stage = EP0_IDLE;
    s_ep0_zlp = 0u;
    s_ep0_rem = 0u;
    s_out_len = 0u;
    s_out_pos = 0u;

    s = usb_lock();
    reg_wr(FADDR, 0x00u);
    reg_wr(INDEX, 0x00u);
    ep_setup_all(0u); /* 只清方向/翻转/FIFO，不动包长：未配置的设备不应抢答 */
    /* 端点中断使能寄存器不随总线复位自动恢复 */
    reg_wr(INTRIN1E, 0x3Fu);
    reg_wr(INTROUT1E, 0x3Fu);
    usb_unlock(s);
}

uint8_t usb_dev_configured(void)
{
    return s_cfg;
}

/*==========================================================================
 * 5. 数据端点（主循环轮询）
 *
 * ep 参数可以是**端点地址**（bit7 = IN，例如 0x82）也可以是端点号（2）：
 * 本工程应用侧统一用 usb_desc.h 里的地址宏（DAP_OUT_EP / DAP_IN_EP ...），
 * 这里统一取低 4 位。端点号 0 是 EP0（不走这几个 API），6..15 不存在。
 *========================================================================*/

int8_t usb_ep_in_send(uint8_t ep, const __xdata uint8_t *data, uint8_t len)
{
    uint8_t epnum = (uint8_t)(ep & 0x0Fu);
    uint8_t csr;
    uint8_t i;
    uint8_t s;

    if ((epnum == 0u) || (epnum > 5u) || (s_cfg == 0u)) {
        return -1;
    }
    if (len > s_in_mps[epnum]) { /* 不能超过该端点自己的 wMaxPacketSize */
        return -1;
    }
    if ((data == 0) && (len != 0u)) {
        return -1;
    }

    s = usb_lock();
    reg_wr(INDEX, epnum);

    csr = reg_rd(INCSR1);
    if (csr & INUNDRUN) { /* 主机来取时 FIFO 没数据：写 0 清 */
        reg_wr(INCSR1, 0x00u);
        csr = reg_rd(INCSR1);
    }
    if (csr & INSTSTL) { /* 上次 STALL 已发出：清状态位（保留 stall 请求位） */
        reg_wr(INCSR1, (uint8_t)(csr & INSDSTL));
        csr = reg_rd(INCSR1);
    }
    if (csr & INIPRDY) { /* 上一包还没被主机取走 */
        reg_wr(INDEX, 0x00u);
        usb_unlock(s);
        return -1;
    }

    for (i = 0u; i < len; i++) {
        reg_wr((uint8_t)(FIFO0 + epnum), data[i]);
    }
    /* INCSR1 是整字节寄存器：保留 INSDSTL（halt 态），只置 IPRDY。
     * len < 64 时主机看到的就是短包（bulk 结束标志）。 */
    reg_wr(INCSR1, (uint8_t)((csr & INSDSTL) | INIPRDY));
    reg_wr(INDEX, 0x00u);
    usb_unlock(s);
    return 0;
}

uint8_t usb_ep_in_busy(uint8_t ep)
{
    uint8_t epnum = (uint8_t)(ep & 0x0Fu);
    uint8_t csr;
    uint8_t s;

    if ((epnum == 0u) || (epnum > 5u)) {
        return 0u;
    }
    s = usb_lock();
    reg_wr(INDEX, epnum);
    csr = reg_rd(INCSR1);
    reg_wr(INDEX, 0x00u);
    usb_unlock(s);
    return (uint8_t)((csr & INIPRDY) ? 1u : 0u);
}

uint8_t usb_ep_out_count(uint8_t ep)
{
    uint8_t epnum = (uint8_t)(ep & 0x0Fu);
    uint8_t csr;
    uint8_t n;
    uint8_t s;

    if ((epnum == 0u) || (epnum > 5u) || (s_cfg == 0u)) {
        return USB_EP_NO_PACKET;
    }
    s = usb_lock();
    reg_wr(INDEX, epnum);
    csr = reg_rd(OUTCSR1);
    if (csr & OUTSTSTL) { /* 端点被 STALL 过：清掉（OUTCLRDT 会连带清 OPRDY，
                           * 所以要把当前 OPRDY 一起写回） */
        reg_wr(OUTCSR1, (uint8_t)(OUTCLRDT | (csr & OUTOPRDY)));
        csr = reg_rd(OUTCSR1);
    }
    if ((csr & OUTOPRDY) == 0u) {
        reg_wr(INDEX, 0x00u);
        usb_unlock(s);
        return USB_EP_NO_PACKET;
    }
    n = reg_rd(OUTCOUNT1);
    if ((reg_rd(OUTCOUNT2) & 0x07u) != 0u) {
        n = (uint8_t)USB_EP_MPS; /* 理论不可能（<=64B 包） */
    }
    if (n > (uint8_t)USB_EP_MPS) {
        n = (uint8_t)USB_EP_MPS;
    }
    reg_wr(INDEX, 0x00u);
    usb_unlock(s);
    return n;
}

uint8_t usb_ep_out_fetch(uint8_t ep, __xdata uint8_t *buf)
{
    uint8_t epnum = (uint8_t)(ep & 0x0Fu);
    uint8_t csr;
    uint8_t n;
    uint8_t i;
    uint8_t s;

    if ((epnum == 0u) || (epnum > 5u) || (s_cfg == 0u)) {
        return 0u;
    }
    s = usb_lock();
    reg_wr(INDEX, epnum);
    csr = reg_rd(OUTCSR1);
    if (csr & OUTSTSTL) {
        reg_wr(OUTCSR1, (uint8_t)(OUTCLRDT | (csr & OUTOPRDY)));
        csr = reg_rd(OUTCSR1);
    }
    if ((csr & OUTOPRDY) == 0u) {
        reg_wr(INDEX, 0x00u);
        usb_unlock(s);
        return 0u;
    }
    n = reg_rd(OUTCOUNT1);
    if ((reg_rd(OUTCOUNT2) & 0x07u) != 0u) {
        n = (uint8_t)USB_EP_MPS;
    }
    if (n > (uint8_t)USB_EP_MPS) {
        n = (uint8_t)USB_EP_MPS;
    }
    for (i = 0u; i < n; i++) {
        buf[i] = reg_rd((uint8_t)(FIFO0 + epnum));
    }
    /* 写 0 到 OPRDY = ACK 下一包；保留 OUTSDSTL（stall 请求位） */
    reg_wr(OUTCSR1, (uint8_t)(csr & OUTSDSTL));
    reg_wr(INDEX, 0x00u);
    usb_unlock(s);
    return n;
}

void usb_dev_irq_suspend(void)
{
    s_suspend_saved = (uint8_t)(IE2 & 0x80u);
    IE2 &= (uint8_t)0x7Fu;
}

void usb_dev_irq_resume(void)
{
    if (s_suspend_saved != 0u) {
        IE2 |= 0x80u;
    }
}

/*==========================================================================
 * 6. 初始化 / 中断入口
 *========================================================================*/

void usb_dev_init(void)
{
    uint8_t i;

    /* P_SW2.7 = EAXFR：允许访问扩展 SFR（IRC48MCR 在 0xFE07） */
    P_SW2 |= 0x80u;

    /* P3.0/P3.1 = USB D-/D+，必须设为高阻 */
    P3M0 &= (uint8_t)~0x03u;
    P3M1 |= 0x03u;

    /* 内部 48MHz USB 专用 IRC：使能并等稳定（上机已验证） */
    IRC48MCR = 0x80u;
    while ((IRC48MCR & 0x01u) == 0u) {
    }

    USBCLK = 0x00u; /* 不倍频、PLL 源 12M */
    USBCON = 0x90u; /* ENUSB | PUEN：使能 USB 与 DP 1.5K 上拉 */

    /* 状态复位（不依赖静态初始化器：SDCC 的 XISEG 拷贝在 STC8H 上不可靠） */
    s_cfg = 0u;
    s_stage = EP0_IDLE;
    s_ep0_rem = 0u;
    s_ep0_zlp = 0u;
    s_out_len = 0u;
    s_out_pos = 0u;
    s_in_mask = 0u;
    s_out_mask = 0u;
    for (i = 0u; i < 6u; i++) {
        s_in_mps[i] = (uint8_t)USB_EP_MPS;
    }
    s_suspend_saved = 0u;

    reg_wr(FADDR, 0x00u);
    reg_wr(POWER, 0x81u); /* ISOUD | ENSUS（初始化序列） */
    reg_wr(INTRIN1E, 0x3Fu);
    reg_wr(INTROUT1E, 0x3Fu);
    reg_wr(INTRUSBE, 0x07u); /* RSTIE | RSUIE | SUSIE；不开 SOF 省 CPU */
    reg_wr(POWER, 0x01u);

    /* EP0：64 字节（INMAXP/OUTMAXP 单位 8 字节） */
    reg_wr(INDEX, 0x00u);
    reg_wr(INMAXP, (uint8_t)(USB_EP_MPS / 8u));
    reg_wr(OUTMAXP, (uint8_t)(USB_EP_MPS / 8u));
    reg_wr(CSR0, SSUEND); /* 清可能残留的 SUEND（Setup End） */

    IE2 |= 0x80u; /* EUSB：USB 中断使能。应用只需在之后 EA = 1。 */
}

/* USB 中断（向量 25 = 0x00CB）。【SDCC 要点】定义必须带 __interrupt 属性
 * （否则生成 ret 而不是 reti），原型在 stc_usb_dev.h 里带同样属性声明过，
 * main 所在 TU 据此生成 0x00CB 的向量跳转。 */
STC_ISR(usb_dev_irq, USB_VECTOR)
{
    uint8_t intrusb;
    uint8_t intrin;
    uint8_t introut;

    /* 三个标志寄存器各读一次：硬件在读后自动清全部标志。INTRIN1/INTROUT1
     * 必须读，否则中断会一直挂着。数据端点的事件由主循环轮询寄存器，
     * 所以这里读到 ENDPOINT 位只需要丢弃。 */
    intrusb = reg_rd(INTRUSB);
    intrin = reg_rd(INTRIN1);
    introut = reg_rd(INTROUT1);
    (void)introut;

    if (intrusb & RSTIF) { /* 总线复位 */
        usb_bus_reset();
        /* 复位后不能直接 return：同一轮读取里可能还挂着 EP0 的 SETUP */
    }

    if (intrin & EP0IF) { /* EP0 控制传输 */
        reg_wr(INDEX, 0x00u);
        ep0_isr();
    }

    /* 中断返回前 INDEX 归 0：EP0 的 CSR0/COUNT0/FIFO0 只在 INDEX=0 下有效 */
    reg_wr(INDEX, 0x00u);
}
