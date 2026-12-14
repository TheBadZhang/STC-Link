/*
 * STC-Link —— 精简镜像（stc-link-lite）主程序
 *
 * 镜像定位：只做 CMSIS-DAP v2 bulk（SWD），不含 CDC/UART 桥，命令层用 dap_min.c
 * 而不是 dap/DAP.c —— 目标是把 Flash 压到 12 KiB 以内。
 * 设备描述符走 usb_desc.c 的 DAP-only 分支（2 接口 + IAD，49B 配置 + MS OS 2.0），
 * Windows 下仍由 WinUSB 免驱绑定，主机端识别方式与完整镜像一致。
 *
 * 启动顺序（与完整镜像 main.c 一致，顺序不能变）：
 *   1. P_SW2 |= 0x80  -> EAXFR，允许访问扩展 SFR（IRC48MCR 等在 xdata 区）
 *   2. board_init()   -> LED / SWD 引脚 / NRESET 进入安全状态
 *   3. usb_dev_init() -> USB 硬件初始化（IRC48M/P3.0/P3.1/USBCLK/EP0/中断使能），
 *      函数末尾打开 EUSB（IE2.7）
 *   4. EA = 1         -> 全局开中断，USB 中断这才真正开始服务
 *
 * 中断向量：USB 向量（0x00CB）由设备栈 stc_usb_dev.c 定义；SDCC 只在**含 main
 * 的 TU** 生成中断向量表，所以本文件必须包含 usb_desc.h（-> stc_usb_dev.h）
 * 让编译器看到 STC_ISR(usb_dev_irq, USB_VECTOR) 声明。
 * 精简镜像没有 CDC，因此不需要 UART2 向量声明。
 *
 * 数据通路（主循环轮询，单包）：
 *   EP1 OUT 有包 -> usb_ep_out_fetch -> dap_process -> usb_ep_in_send(EP2)
 *   EP2 还忙（上一包主机没取走）时**不取**新的 OUT 包：不 ACK = 硬件 NAK，
 *   主机侧被自然限速，不丢数据（与完整镜像 main.c 的背压策略一致）。
 */

#include "config.h" /* MAIN_Fosc + SFR + STC_ISR */
#include "board.h"
#include "usb_desc.h" /* usb_ident.h + STC8H 设备栈（含 USB ISR 声明） */
#include "swd_phys.h" /* swd_* API + DAP_TRANSFER_* / DP_* 宏 */

/*==========================================================================
 * DAP 命令层（lite）：SWD 子集 + 固定 64 字节 bulk 单包
 * （原 dap_min.c/.h，已合并进本文件）
 *========================================================================*/

#include <stdint.h>

/* 本固件固定使用 64 字节 bulk 报文（全速 USB 数据端点包长），一次只处理一条命令 */
#define DAP_PACKET_SIZE  64u
#define DAP_PACKET_COUNT 1u

#define DAP_FW_VER "2.1.0"

#define DAP_OK    0x00u
#define DAP_ERROR 0xFFu

/* ---- CMSIS-DAP 命令 ID ---- */
#define ID_DAP_Info              0x00u
#define ID_DAP_HostStatus        0x01u
#define ID_DAP_Connect           0x02u
#define ID_DAP_Disconnect        0x03u
#define ID_DAP_TransferConfigure 0x04u
#define ID_DAP_Transfer          0x05u
#define ID_DAP_TransferBlock     0x06u
#define ID_DAP_TransferAbort     0x07u
#define ID_DAP_WriteABORT        0x08u
#define ID_DAP_Delay             0x09u
#define ID_DAP_ResetTarget       0x0Au
#define ID_DAP_SWJ_Pins          0x10u
#define ID_DAP_SWJ_Clock         0x11u
#define ID_DAP_SWJ_Sequence      0x12u
#define ID_DAP_SWD_Configure     0x13u
#define ID_DAP_SWD_Sequence      0x1Du

/* ---- DAP 端口 ---- */
#define DAP_PORT_AUTODETECT 0u
#define DAP_PORT_DISABLED   0u
#define DAP_PORT_SWD        1u
#define DAP_PORT_JTAG       2u
#define DAP_DEFAULT_PORT    DAP_PORT_SWD

/* ---- DAP_Info ID ---- */
#define DAP_ID_VENDOR        0x01u
#define DAP_ID_PRODUCT       0x02u
#define DAP_ID_SER_NUM       0x03u
#define DAP_ID_FW_VER        0x04u
#define DAP_ID_DEVICE_VENDOR 0x05u
#define DAP_ID_DEVICE_NAME   0x06u
#define DAP_ID_CAPABILITIES  0xF0u
#define DAP_ID_TIMESTAMP_CLOCK 0xF1u
#define DAP_ID_SWO_BUFFER_SIZE 0xFDu
#define DAP_ID_PACKET_COUNT  0xFEu
#define DAP_ID_PACKET_SIZE   0xFFu

/* ---- DAP_HostStatus 类型 ---- */
#define DAP_DEBUGGER_CONNECTED 0u
#define DAP_TARGET_RUNNING     1u

/* ---- DAP_SWJ_Pins 位 ---- */
#define DAP_SWJ_SWCLK_TCK_BIT 0x01u
#define DAP_SWJ_SWDIO_TMS_BIT 0x02u
#define DAP_SWJ_nRESET_BIT    0x80u

/* ---- DAP_SWD_Sequence 位 ---- */
#define SWD_SEQUENCE_CLK 0x3Fu
#define SWD_SEQUENCE_DIN 0x80u

/**
 * 处理一包 CMSIS-DAP 命令。
 *
 * @param req 64 字节请求（来自 USB bulk OUT 报文）
 * @param res 64 字节响应缓冲区（函数按需写，调用方负责整包发送）
 * @return 响应有效长度（含命令 ID），不超过 64
 */
uint8_t dap_process(__xdata uint8_t *req, __xdata uint8_t *res);

/** 根据 DAP_HostStatus 更新两颗 LED（低电平点亮）。 */
void dap_led_update(void);



/* ---- 主循环请求/响应缓冲区（设备栈的端点 API 收 __xdata 指针） ---- */
static __xdata uint8_t dap_req[DAP_PACKET_SIZE];
static __xdata uint8_t dap_res[DAP_PACKET_SIZE];

/**
 * 类请求处理（设备栈在 USB 中断上下文直接调用）。
 *
 * 精简镜像没有 CDC/自定义类接口：接口 0 是 vendor 类，但 WinUSB 只走 bulk 数据
 * 通路、不向它发类请求；其余类/自定义请求一律 STALL（返回 -1）。
 * 完整镜像里这个符号由 usb_desc.c 提供（转发给 CDC 桥），lite 因为
 * 不编译 CDC 桥，所以在本文件提供。
 */
int8_t usb_app_class_setup(const struct usb_setup_packet *setup,
                           const uint8_t *out_data, uint8_t out_len,
                           const uint8_t **in_data, uint16_t *in_len)
{
    (void)setup;
    (void)out_data;
    (void)out_len;
    (void)in_data;
    (void)in_len;
    return -1; /* STALL */
}

/* DAP_HostStatus 状态（用于两颗 LED） */
static uint8_t dap_debugger_connected = 0u;
static uint8_t dap_target_running = 0u;

/* 传输配置 */
static uint16_t wait_retry_count = 100u;
static uint16_t match_retry_count = 100u;

/* SWD 数据工作区（__data 让 32 位数据相位的位循环不必访问 XRAM） */
static __data uint8_t data_buf[4];
static __data uint8_t scratch_buf[4];
static __data uint8_t match_value[4];
static __data uint8_t match_mask[4];

/* ------------------------------------------------------------------------ */
/* 小工具                                                                   */
/* ------------------------------------------------------------------------ */

static void copy4_to_data(__data uint8_t *dst, __xdata uint8_t *src)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    dst[3] = src[3];
}

static void copy4_from_data(__xdata uint8_t *dst, __data uint8_t *src)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    dst[3] = src[3];
}

/* 把字符串（代码空间常量或 board_serial() 的 XRAM 缓冲区）复制到响应缓冲区，
 * 返回长度。src 用通用指针，两种来源都支持。 */
static uint8_t copy_string(__xdata uint8_t *dst, const char *src)
{
    __data uint8_t n = 0u;

    while (src[n] != '\0') {
        dst[n] = (uint8_t)src[n];
        n++;
    }
    return n;
}

/* ------------------------------------------------------------------------ */
/* 命令实现                                                                 */
/* ------------------------------------------------------------------------ */

static uint8_t dap_info(uint8_t id, __xdata uint8_t *info)
{
    switch (id) {
    case DAP_ID_VENDOR:
        return copy_string(info, USB_STR_VENDOR);
    case DAP_ID_PRODUCT:
        return copy_string(info, USB_STR_PRODUCT);
    case DAP_ID_SER_NUM:
        /* 与 USB iSerialNumber 同一个串：board_init() 用芯片唯一 ID 生成，
         * 多台探针天然唯一（原因见 board.h）。 */
        return copy_string(info, board_serial());
    case DAP_ID_FW_VER:
        return copy_string(info, DAP_FW_VER);
    /* 0x05/0x06（Target Device Vendor/Name）不提供：本镜像不绑定固定目标，
     * 返回 0 = 未知，与完整镜像的 TARGET_FIXED=0 语义一致（也省两条字符串）。 */
    case DAP_ID_CAPABILITIES:
        info[0] = 0x01u; /* SWD only */
        return 1u;
    case DAP_ID_PACKET_COUNT:
        info[0] = DAP_PACKET_COUNT;
        return 1u;
    case DAP_ID_PACKET_SIZE:
        info[0] = (uint8_t)(DAP_PACKET_SIZE & 0xFFu);
        info[1] = (uint8_t)(DAP_PACKET_SIZE >> 8);
        return 2u;
    default:
        return 0u;
    }
}

static uint8_t dap_host_status(__xdata uint8_t *req)
{
    switch (req[0]) {
    case DAP_DEBUGGER_CONNECTED:
        dap_debugger_connected = (uint8_t)(req[1] & 1u);
        return DAP_OK;
    case DAP_TARGET_RUNNING:
        dap_target_running = (uint8_t)(req[1] & 1u);
        return DAP_OK;
    default:
        return DAP_ERROR;
    }
}

static uint8_t dap_connect(__xdata uint8_t *req)
{
    __data uint8_t port = req[0];

    if (port == DAP_PORT_AUTODETECT) {
        port = DAP_DEFAULT_PORT;
    }
    if (port == DAP_PORT_SWD) {
        swd_port_setup();
        return DAP_PORT_SWD;
    }
    swd_port_off();
    return DAP_PORT_DISABLED;
}

static uint8_t dap_disconnect(void)
{
    swd_port_off();
    dap_debugger_connected = 0u;
    dap_target_running = 0u;
    return DAP_OK;
}

static uint8_t dap_transfer_configure(__xdata uint8_t *req)
{
    swd_idle_cycles = req[0];
    wait_retry_count = (uint16_t)req[1] | ((uint16_t)req[2] << 8);
    match_retry_count = (uint16_t)req[3] | ((uint16_t)req[4] << 8);
    return DAP_OK;
}

static uint8_t dap_swd_configure(__xdata uint8_t *req)
{
    __data uint8_t value = req[0];

    /* lite 只保留 3 MHz 汇编快路径：turnaround 固定为 1；
     * data_phase 仍按主机配置用于 WAIT/FAULT 收尾。 */
    swd_turnaround = 1u;
    swd_data_phase = (uint8_t)((value & 0x04u) ? 1u : 0u);
    return DAP_OK;
}

static uint8_t dap_swj_clock(__xdata uint8_t *req)
{
    __data uint32_t hz;

    hz = (uint32_t)req[0]
       | ((uint32_t)req[1] << 8)
       | ((uint32_t)req[2] << 16)
       | ((uint32_t)req[3] << 24);
    swd_set_clock(hz);
    return DAP_OK;
}

static uint8_t dap_swj_sequence(__xdata uint8_t *req)
{
    __data uint16_t count = req[0];

    if (count == 0u) {
        count = 256u;
    }
    swj_sequence(count, req + 1);
    return DAP_OK;
}

static uint8_t dap_swj_pins(__xdata uint8_t *req)
{
    __data uint8_t value = req[0];
    __data uint8_t select = req[1];
    __data uint32_t wait;

    wait = (uint32_t)req[2]
         | ((uint32_t)req[3] << 8)
         | ((uint32_t)req[4] << 16)
         | ((uint32_t)req[5] << 24);

    swd_pins_write(value, select);
    if (wait != 0UL) {
        swd_delay_us(wait);
    }
    return swd_pins_read();
}

static uint8_t dap_delay(__xdata uint8_t *req)
{
    __data uint16_t us = (uint16_t)req[0] | ((uint16_t)req[1] << 8);

    swd_delay_us(us);
    return DAP_OK;
}

static uint8_t dap_reset_target(__xdata uint8_t *res)
{
    swd_reset_target();
    res[0] = DAP_OK;
    res[1] = 0x00u; /* 不执行额外的 vendor 复位序列 */
    return 2u;
}

static uint8_t dap_write_abort(__xdata uint8_t *req)
{
    copy4_to_data(data_buf, req + 1); /* req[0] = DAP index */
    (void)swd_transfer(DP_ABORT, data_buf);
    return DAP_OK;
}

/* ------------------------------------------------------------------------ */
/* DAP_Transfer (0x05)                                                      */
/* ------------------------------------------------------------------------ */

static uint8_t dap_transfer(__xdata uint8_t *req, __xdata uint8_t *res)
{
    __xdata uint8_t *rq;
    __xdata uint8_t *response_head;
    __xdata uint8_t *rs;
    __data uint8_t request_count;
    __data uint8_t request_value;
    __data uint8_t response_count = 0u;
    __data uint8_t response_value = DAP_TRANSFER_OK;
    __data uint8_t post_read = 0u;
    __data uint8_t check_write = 0u;
    __data uint16_t retry;
    __data uint16_t match_left;

    response_head = res;
    rs = res + 2u;
    rq = req + 1u; /* 跳过 DAP index */

    request_count = *rq++;

    while (request_count--) {
        request_value = *rq++;

        if (request_value & DAP_TRANSFER_RnW) {
            /* ---------- 读寄存器 ---------- */
            if (post_read) {
                retry = wait_retry_count;
                if ((request_value & (DAP_TRANSFER_APnDP | DAP_TRANSFER_MATCH_VALUE)) == DAP_TRANSFER_APnDP) {
                    do {
                        response_value = swd_transfer(request_value, data_buf);
                    } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
                } else {
                    do {
                        response_value = swd_transfer((uint8_t)(DP_RDBUFF | DAP_TRANSFER_RnW), data_buf);
                    } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
                    post_read = 0u;
                }
                if (response_value != DAP_TRANSFER_OK) {
                    break;
                }
                if ((uint8_t)(rs - response_head) + 4u > DAP_PACKET_SIZE) {
                    break;
                }
                copy4_from_data(rs, data_buf);
                rs += 4;
            }

            if (request_value & DAP_TRANSFER_MATCH_VALUE) {
                /* 带值匹配的读 */
                copy4_to_data(match_value, rq);
                rq += 4;
                match_left = match_retry_count;

                if (request_value & DAP_TRANSFER_APnDP) {
                    retry = wait_retry_count;
                    do {
                        response_value = swd_transfer(request_value, scratch_buf);
                    } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
                    if (response_value != DAP_TRANSFER_OK) {
                        break;
                    }
                }
                do {
                    retry = wait_retry_count;
                    do {
                        response_value = swd_transfer(request_value, data_buf);
                    } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
                    if (response_value != DAP_TRANSFER_OK) {
                        break;
                    }
                } while (((data_buf[0] & match_mask[0]) != match_value[0]
                       || (data_buf[1] & match_mask[1]) != match_value[1]
                       || (data_buf[2] & match_mask[2]) != match_value[2]
                       || (data_buf[3] & match_mask[3]) != match_value[3])
                       && match_left--);

                if ((data_buf[0] & match_mask[0]) != match_value[0]
                 || (data_buf[1] & match_mask[1]) != match_value[1]
                 || (data_buf[2] & match_mask[2]) != match_value[2]
                 || (data_buf[3] & match_mask[3]) != match_value[3]) {
                    response_value |= DAP_TRANSFER_MISMATCH;
                }
                if (response_value != DAP_TRANSFER_OK) {
                    break;
                }
            } else {
                /* 普通读 */
                retry = wait_retry_count;
                if (request_value & DAP_TRANSFER_APnDP) {
                    if (!post_read) {
                        do {
                            response_value = swd_transfer(request_value, scratch_buf);
                        } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
                        if (response_value != DAP_TRANSFER_OK) {
                            break;
                        }
                        post_read = 1u;
                    }
                } else {
                    do {
                        response_value = swd_transfer(request_value, data_buf);
                    } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
                    if (response_value != DAP_TRANSFER_OK) {
                        break;
                    }
                    if ((uint8_t)(rs - response_head) + 4u > DAP_PACKET_SIZE) {
                        break;
                    }
                    copy4_from_data(rs, data_buf);
                    rs += 4;
                }
            }
            check_write = 0u;
        } else {
            /* ---------- 写寄存器 ---------- */
            if (post_read) {
                retry = wait_retry_count;
                do {
                    response_value = swd_transfer((uint8_t)(DP_RDBUFF | DAP_TRANSFER_RnW), data_buf);
                } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
                if (response_value != DAP_TRANSFER_OK) {
                    break;
                }
                if ((uint8_t)(rs - response_head) + 4u > DAP_PACKET_SIZE) {
                    break;
                }
                copy4_from_data(rs, data_buf);
                rs += 4;
                post_read = 0u;
            }

            copy4_to_data(data_buf, rq);
            rq += 4;

            if (request_value & DAP_TRANSFER_MATCH_MASK) {
                /* 只设置匹配掩码，不产生 SWD 传输 */
                match_mask[0] = data_buf[0];
                match_mask[1] = data_buf[1];
                match_mask[2] = data_buf[2];
                match_mask[3] = data_buf[3];
                response_value = DAP_TRANSFER_OK;
            } else {
                retry = wait_retry_count;
                do {
                    response_value = swd_transfer(request_value, data_buf);
                } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
                if (response_value != DAP_TRANSFER_OK) {
                    break;
                }
                check_write = 1u;
            }
        }

        response_count++;
    }

    /* 跳过被取消的请求（保持请求指针语义一致） */
    while (request_count--) {
        request_value = *rq++;
        if (request_value & DAP_TRANSFER_RnW) {
            if (request_value & DAP_TRANSFER_MATCH_VALUE) {
                rq += 4;
            }
        } else {
            rq += 4;
        }
    }

    if (response_value == DAP_TRANSFER_OK) {
        if (post_read) {
            retry = wait_retry_count;
            do {
                response_value = swd_transfer((uint8_t)(DP_RDBUFF | DAP_TRANSFER_RnW), data_buf);
            } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
            if (response_value == DAP_TRANSFER_OK
             && (uint8_t)(rs - response_head) + 4u <= DAP_PACKET_SIZE) {
                copy4_from_data(rs, data_buf);
                rs += 4;
            }
        } else if (check_write) {
            retry = wait_retry_count;
            do {
                response_value = swd_transfer((uint8_t)(DP_RDBUFF | DAP_TRANSFER_RnW), scratch_buf);
            } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
        }
    }

    response_head[0] = response_count;
    response_head[1] = response_value;
    return (uint8_t)(rs - response_head);
}

/* ------------------------------------------------------------------------ */
/* DAP_TransferBlock (0x06)                                                 */
/* ------------------------------------------------------------------------ */

static uint8_t dap_transfer_block(__xdata uint8_t *req, __xdata uint8_t *res)
{
    __xdata uint8_t *rq;
    __xdata uint8_t *response_head;
    __xdata uint8_t *rs;
    __data uint16_t request_count;
    __data uint16_t response_count = 0u;
    __data uint8_t request_value;
    __data uint8_t response_value = DAP_TRANSFER_OK;
    __data uint16_t retry;

    response_head = res;
    rs = res + 3u;
    rq = req + 1u; /* DAP index */

    request_count = (uint16_t)rq[0] | ((uint16_t)rq[1] << 8);
    rq += 2;
    request_value = *rq++;

    if (request_count == 0u) {
        goto end;
    }

    if (request_value & DAP_TRANSFER_RnW) {
        /* 块读 */
        if (request_value & DAP_TRANSFER_APnDP) {
            retry = wait_retry_count;
            do {
                response_value = swd_transfer(request_value, scratch_buf);
            } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
            if (response_value != DAP_TRANSFER_OK) {
                goto end;
            }
        }
        while (request_count--) {
            if ((uint8_t)(rs - response_head) + 4u > DAP_PACKET_SIZE) {
                break;
            }
            retry = wait_retry_count;
            if (request_count == 0u && (request_value & DAP_TRANSFER_APnDP)) {
                do {
                    response_value = swd_transfer((uint8_t)(DP_RDBUFF | DAP_TRANSFER_RnW), data_buf);
                } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
            } else {
                do {
                    response_value = swd_transfer(request_value, data_buf);
                } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
            }
            if (response_value != DAP_TRANSFER_OK) {
                goto end;
            }
            copy4_from_data(rs, data_buf);
            rs += 4;
            response_count++;
        }
    } else {
        /* 块写 */
        while (request_count--) {
            copy4_to_data(data_buf, rq);
            rq += 4;
            retry = wait_retry_count;
            do {
                response_value = swd_transfer(request_value, data_buf);
            } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
            if (response_value != DAP_TRANSFER_OK) {
                goto end;
            }
            response_count++;
        }
        /* 读一次 RDBUFF，确保最后一次写完成（posted write 语义） */
        retry = wait_retry_count;
        do {
            response_value = swd_transfer((uint8_t)(DP_RDBUFF | DAP_TRANSFER_RnW), scratch_buf);
        } while ((response_value == DAP_TRANSFER_WAIT) && retry--);
    }

end:
    response_head[0] = (uint8_t)(response_count & 0xFFu);
    response_head[1] = (uint8_t)(response_count >> 8);
    response_head[2] = response_value;
    return (uint8_t)(rs - response_head);
}

/* ------------------------------------------------------------------------ */
/* DAP_SWD_Sequence (0x1D)                                                  */
/* ------------------------------------------------------------------------ */

static uint8_t dap_swd_sequence(__xdata uint8_t *req, __xdata uint8_t *res)
{
    __xdata uint8_t *rq = req;
    __xdata uint8_t *rs = res;
    __data uint8_t sequence_count;
    __data uint8_t sequence_info;
    __data uint8_t count;
    __data uint8_t response_count = 1u; /* 状态字节 */

    *rs++ = DAP_OK;

    sequence_count = *rq++;
    while (sequence_count--) {
        sequence_info = *rq++;
        count = sequence_info & SWD_SEQUENCE_CLK;
        if (count == 0u) {
            count = 64u;
        }
        if (sequence_info & SWD_SEQUENCE_DIN) {
            swd_sequence(sequence_info, (__xdata uint8_t *)0, rs);
            count = (uint8_t)((count + 7u) >> 3);
            rs += count;
            response_count = (uint8_t)(response_count + count);
        } else {
            count = (uint8_t)((count + 7u) >> 3);
            swd_sequence(sequence_info, rq, (__xdata uint8_t *)0);
            rq += count;
        }
    }
    return response_count;
}

/* ------------------------------------------------------------------------ */
/* 命令分发                                                                 */
/* ------------------------------------------------------------------------ */

uint8_t dap_process(__xdata uint8_t *req, __xdata uint8_t *res)
{
    __data uint8_t cmd = req[0];
    __data uint8_t num;
    __data uint8_t total;

    res[0] = cmd;

    switch (cmd) {
    case ID_DAP_Info:
        num = dap_info(req[1], res + 2);
        res[1] = num;
        total = (uint8_t)(num + 2u);
        break;

    case ID_DAP_HostStatus:
        res[1] = dap_host_status(req + 1);
        total = 2u;
        break;

    case ID_DAP_Connect:
        res[1] = dap_connect(req + 1);
        total = 2u;
        break;

    case ID_DAP_Disconnect:
        res[1] = dap_disconnect();
        total = 2u;
        break;

    case ID_DAP_TransferConfigure:
        res[1] = dap_transfer_configure(req + 1);
        total = 2u;
        break;

    case ID_DAP_Transfer:
        num = dap_transfer(req + 1, res + 1);
        total = (uint8_t)(num + 1u);
        break;

    case ID_DAP_TransferBlock:
        num = dap_transfer_block(req + 1, res + 1);
        total = (uint8_t)(num + 1u);
        break;

    case ID_DAP_TransferAbort:
        res[1] = DAP_OK;
        total = 2u;
        break;

    case ID_DAP_WriteABORT:
        res[1] = dap_write_abort(req + 1);
        total = 2u;
        break;

    case ID_DAP_Delay:
        res[1] = dap_delay(req + 1);
        total = 2u;
        break;

    case ID_DAP_ResetTarget:
        num = dap_reset_target(res + 1);
        total = (uint8_t)(num + 1u);
        break;

    case ID_DAP_SWJ_Pins:
        res[1] = dap_swj_pins(req + 1);
        total = 2u;
        break;

    case ID_DAP_SWJ_Clock:
        res[1] = dap_swj_clock(req + 1);
        total = 2u;
        break;

    case ID_DAP_SWJ_Sequence:
        res[1] = dap_swj_sequence(req + 1);
        total = 2u;
        break;

    case ID_DAP_SWD_Configure:
        res[1] = dap_swd_configure(req + 1);
        total = 2u;
        break;

    case ID_DAP_SWD_Sequence:
        num = dap_swd_sequence(req + 1, res + 1);
        total = (uint8_t)(num + 1u);
        break;

    default:
        /* 不支持的命令：CMSIS-DAP 规定回 0xFF 作为命令 ID */
        res[0] = 0xFFu;
        total = 1u;
        break;
    }

    if (total > DAP_PACKET_SIZE) {
        total = DAP_PACKET_SIZE;
    }
    return total;
}

/* ------------------------------------------------------------------------ */
/* LED 状态                                                                 */
/* ------------------------------------------------------------------------ */

void dap_led_update(void)
{
    /* LED_DAP：上位机已连接（DAP_HostStatus CONNECTED）时常亮；
     * LED_UART：目标正在运行（DAP_HostStatus RUNNING）时点亮。
     * 精简镜像不做"未连接心跳"：省掉 32 位计数器，Flash 预算优先。 */
    if (dap_debugger_connected) {
        LED_ON(PIN_LED_DAP);
    } else {
        LED_OFF(PIN_LED_DAP);
    }

    if (dap_target_running) {
        LED_ON(PIN_LED_UART);
    } else {
        LED_OFF(PIN_LED_UART);
    }
}

int main(void)
{
    uint8_t n;

    P_SW2 |= 0x80; /* EAXFR */

    board_init();

    usb_dev_init(); /* USB 硬件初始化 + EUSB，函数末尾不置 EA */

    EA = 1; /* USB ISR 从这一刻开始服务 */

    for (;;) {
        /* LED 维护（DAP_HostStatus 只置状态，这里刷新引脚） */
        dap_led_update();

        /* 未配置 / EP2 还有包没被取走：本轮什么都不做（主机被硬件 NAK） */
        if ((usb_dev_configured() == 0u) || (usb_ep_in_busy(DAP_IN_EP) != 0u)) {
            continue;
        }

        n = usb_ep_out_count(DAP_OUT_EP);
        if (n == USB_EP_NO_PACKET) {
            continue;
        }
        (void)usb_ep_out_fetch(DAP_OUT_EP, dap_req);
        if (n == 0u) {
            continue; /* 零长度包：只 ACK，不产生响应 */
        }

        /* 执行期间暂停 USB 中断：DAP_TransferBlock 是最深的调用链
         * （dap_process -> swd_transfer），USB ISR 再抢一层会把 IRAM 栈打穿。
         * 与完整镜像 main.c 的处理一致。 */
        usb_dev_irq_suspend();
        n = dap_process(dap_req, dap_res);
        usb_dev_irq_resume();

        /* 进入本轮时 EP2 已确认空闲，这里发送不会因"忙"失败；失败也重试到成功，
         * 避免丢掉一条已经执行过的命令的响应。 */
        while (usb_ep_in_send(DAP_IN_EP, dap_res, n) != 0) {
            /* 等主机取走上一包（USB 中断仍在服务 EP0） */
        }
    }
}
