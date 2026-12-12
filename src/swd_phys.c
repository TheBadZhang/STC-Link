/*
 * STC-Link —— SWD 物理层（STC8H8K64U 软件位翻转）+ 命令层适配
 *
 * 时序约定（与 CMSIS-DAP 规范一致）:
 *   - SWDIO 在 SWCLK 下降沿由发送方更新，接收方在上升沿采样；
 *   - 主机写数据时，先置 SWDIO，再把 SWCLK 拉低 -> 拉高；
 *   - 主机读数据时，先把 SWCLK 拉低 -> 拉高，再采样 SWDIO。
 *
 * 本文件按 DAP_LITE 分两层：
 *   1. 公共位翻转层（两个镜像都用）：swd_port_* / swd_set_clock / swj_sequence /
 *      swd_sequence / swd_transfer / swd_pins_* / swd_delay_us / swd_reset_target；
 *   2. 命令层适配（#if !DAP_LITE，只有完整镜像编进来）：SWJ_Sequence /
 *      SWD_Sequence / SWD_Transfer 三个适配入口 + 目标软复位（写 AIRCR 的
 *      SYSRESETREQ）。lite 镜像不链接完整命令层，这段整个不编译。
 *
 * 速度: 45.1584MHz 下本实现约 0.8~1.2MHz SWCLK（完整镜像开 SWD_UNROLL 后
 *       每字的循环开销更低）；swd_set_clock() 只会更慢，不会超过物理上限。
 *       所有位操作均用 __data 局部变量 + 直接位寻址，避免 large 内存模型把
 *       变量放到 XRAM 造成 DPTR 访问开销。
 */

#include "config.h"
#include "board.h"

#if !DAP_LITE
#include "DAP_config.h" /* 必须先于 DAP.h：提供 __attribute__ / __STATIC_FORCEINLINE 兼容层 */
#include "DAP.h"        /* DAP_Data / DAP_PORT_SWD / DAP_TRANSFER_* */
#endif
#include "swd_phys.h"   /* 公共 API；与 DAP.h 的同名宏用 #ifndef 互斥，顺序无关 */

/* DAP_SWD_Configure / DAP_TransferConfigure 设置的参数 */
__data uint8_t swd_turnaround  = 1;
__data uint8_t swd_data_phase  = 0;
__data uint8_t swd_idle_cycles = 0;

/* 半周期附加延时（循环次数，0 = 全速） */
__data uint8_t swd_half_delay = 0;

#define SWD_SWCLK   PIN_SWCLK
#define SWD_SWDIO   PIN_SWDIO

/*
 * 半周期延时。用 __data 局部变量，循环体 2 个 NOP；
 * 45.1584MHz 下每轮约 6~8 个时钟。
 */
#define SWD_DELAY_HALF() do { \
    uint8_t _sd_n = swd_half_delay; \
    while (_sd_n--) { \
        STC_NOP(); \
        STC_NOP(); \
    } \
} while (0)

/* 写一个 bit：数据在下降沿前建立，上升沿由目标采样 */
/* 位操作全部用宏内联。
 *
 * 原因（2026-12-12 实测）：这些函数每"位"调用一次，SDCC mcs51 下一次调用
 * （传参 + call/ret + 非重入函数的__data 访问）约 20~30 个机器周期，而位操作
 * 本身只要几个周期。实测请求 1MHz 时实际 SWCLK 只有约 0.5MHz，
 * 逐位函数调用吃掉了大半时间。改宏后不再有调用开销。 */
#define SWD_WRITE_BIT(bit) do { \
    SWD_SWDIO = (bit); \
    SWD_SWCLK = 0; \
    SWD_DELAY_HALF(); \
    SWD_SWCLK = 1; \
    SWD_DELAY_HALF(); \
} while (0)

/* 读一个 bit：拉低 SWCLK 后立即采样，再拉高。
 *
 * 采样相位（与 SWD 协议一致）：
 *     SWD 读位时：SWCLK = 0; 采样 SWDIO; SWCLK = 1;
 * 目标在 SWCLK 上升沿切换下一位，主机必须在上升沿之前采样。
 * 之前写成“拉高后再采样”会把 ACK/数据整体错一位：
 * DPIDR 读的 ACK=001 会被读成 100(FAULT) —— 实机上表现为
 * pyOCD DebugPortSetup 报 FAULT ACK。 */
#define SWD_READ_BIT(dst) do { \
    SWD_SWCLK = 0; \
    SWD_DELAY_HALF(); \
    (dst) = SWD_SWDIO ? 1u : 0u; \
    SWD_SWCLK = 1; \
    SWD_DELAY_HALF(); \
} while (0)

/* 空时钟（turnaround / idle / dummy 相位） */
/* 位循环展开开关（默认关）。
 *
 * 实测：把 32 位数据相位从"32 次循环"展开成"4 次整字节"后，
 *   代码体积约 +3.5 KB，但每字耗时明显下降。
 * 体积与速度在这里是硬冲突，所以做成开关：
 *   SWD_UNROLL = 0（默认）  体积优先，保留逐位循环（lite 镜像 stc-link-lite）
 *   SWD_UNROLL = 1          速度优先，整字节展开（完整镜像 stc-link）
 */
#ifndef SWD_UNROLL
#define SWD_UNROLL 0
#endif

#if SWD_UNROLL

/* ---- 整字节展开：32 位数据相位不再"每位一次循环" ----
 *
 * 这几轮性能测试的结论：请求 2MHz 时实际 SWCLK 仍只有 ~0.7MHz，
 * `swd_half_delay` 已经是 0，剩下的开销主要是每 bit 的循环控制与移位。
 * 这里把"取一个字节的 8 个 bit"整段展开，循环次数从 32 次降到 4 次。
 *
 * 临时变量用模块级 __data（swd 只在主循环的 DAP 命令里调用，不重入）。
 */
static __data uint8_t swd_b8_v;   /* 输出用：当前字节 */
static __data uint8_t swd_b8_p;   /* 奇偶校验累加 */
static __data uint8_t swd_b8_r;   /* 读入的单个 bit */
static __data uint8_t swd_b8_acc; /* 读入累积字节 */

#define SWD_WRITE_BYTE(v) do { \
    swd_b8_v = (uint8_t)(v); \
    SWD_WRITE_BIT(swd_b8_v & 1u); swd_b8_p ^= (uint8_t)(swd_b8_v & 1u); swd_b8_v >>= 1; \
    SWD_WRITE_BIT(swd_b8_v & 1u); swd_b8_p ^= (uint8_t)(swd_b8_v & 1u); swd_b8_v >>= 1; \
    SWD_WRITE_BIT(swd_b8_v & 1u); swd_b8_p ^= (uint8_t)(swd_b8_v & 1u); swd_b8_v >>= 1; \
    SWD_WRITE_BIT(swd_b8_v & 1u); swd_b8_p ^= (uint8_t)(swd_b8_v & 1u); swd_b8_v >>= 1; \
    SWD_WRITE_BIT(swd_b8_v & 1u); swd_b8_p ^= (uint8_t)(swd_b8_v & 1u); swd_b8_v >>= 1; \
    SWD_WRITE_BIT(swd_b8_v & 1u); swd_b8_p ^= (uint8_t)(swd_b8_v & 1u); swd_b8_v >>= 1; \
    SWD_WRITE_BIT(swd_b8_v & 1u); swd_b8_p ^= (uint8_t)(swd_b8_v & 1u); swd_b8_v >>= 1; \
    SWD_WRITE_BIT(swd_b8_v & 1u); swd_b8_p ^= (uint8_t)(swd_b8_v & 1u); \
} while (0)

#define SWD_READ_BYTE(dst) do { \
    swd_b8_acc = 0u; \
    SWD_READ_BIT(swd_b8_r); swd_b8_acc = (uint8_t)((swd_b8_acc >> 1) | (swd_b8_r ? 0x80u : 0u)); swd_b8_p ^= swd_b8_r; \
    SWD_READ_BIT(swd_b8_r); swd_b8_acc = (uint8_t)((swd_b8_acc >> 1) | (swd_b8_r ? 0x80u : 0u)); swd_b8_p ^= swd_b8_r; \
    SWD_READ_BIT(swd_b8_r); swd_b8_acc = (uint8_t)((swd_b8_acc >> 1) | (swd_b8_r ? 0x80u : 0u)); swd_b8_p ^= swd_b8_r; \
    SWD_READ_BIT(swd_b8_r); swd_b8_acc = (uint8_t)((swd_b8_acc >> 1) | (swd_b8_r ? 0x80u : 0u)); swd_b8_p ^= swd_b8_r; \
    SWD_READ_BIT(swd_b8_r); swd_b8_acc = (uint8_t)((swd_b8_acc >> 1) | (swd_b8_r ? 0x80u : 0u)); swd_b8_p ^= swd_b8_r; \
    SWD_READ_BIT(swd_b8_r); swd_b8_acc = (uint8_t)((swd_b8_acc >> 1) | (swd_b8_r ? 0x80u : 0u)); swd_b8_p ^= swd_b8_r; \
    SWD_READ_BIT(swd_b8_r); swd_b8_acc = (uint8_t)((swd_b8_acc >> 1) | (swd_b8_r ? 0x80u : 0u)); swd_b8_p ^= swd_b8_r; \
    SWD_READ_BIT(swd_b8_r); swd_b8_acc = (uint8_t)((swd_b8_acc >> 1) | (swd_b8_r ? 0x80u : 0u)); swd_b8_p ^= swd_b8_r; \
    (dst) = swd_b8_acc; \
} while (0)

#endif /* SWD_UNROLL */

#define SWD_CLK() do { \
    SWD_SWCLK = 0; \
    SWD_DELAY_HALF(); \
    SWD_SWCLK = 1; \
    SWD_DELAY_HALF(); \
} while (0)

void swd_port_setup(void)
{
    /* SWCLK: 推挽输出，空闲高 */
    P3M0 |= BM_SWCLK;
    P3M1 &= (uint8_t)~BM_SWCLK;
    SWD_SWCLK = 1;

    /* SWDIO: 推挽输出，空闲高 */
    SWDIO_OUTPUT();
    SWD_SWDIO = 1;

    /* NRESET: 准双向（开漏 + 内部弱上拉），锁存 1 = 释放 */
    P5M0 &= (uint8_t)~BM_NRESET;
    P5M1 &= (uint8_t)~BM_NRESET;
    PIN_NRESET = 1;
}

void swd_port_off(void)
{
    /* SWCLK 变高阻输入（准双向 + 锁存高） */
    SWD_SWCLK = 1;
    P3M0 &= (uint8_t)~BM_SWCLK;

    /* SWDIO 释放 */
    SWDIO_INPUT();

    /* NRESET 释放（准双向弱上拉） */
    P5M0 &= (uint8_t)~BM_NRESET;
    P5M1 &= (uint8_t)~BM_NRESET;
    PIN_NRESET = 1;
}

/*
 * SWCLK 相关上限/默认值（可在 xmake 里 -D 覆盖）
 *
 * 实测（45.1584MHz，读写目标 RAM）：
 *   请求 1 MHz 时约 120 µs/字，对应实际 SWCLK 约 **0.5~0.6 MHz** ——
 *   下面的"延时补偿常数"（固定 12 周期 / 每轮 9 周期）是按 24MHz 下的
 *   位操作节奏标定的，在 45MHz 下偏保守，实际只跑到请求值的一半左右。
 *
 * 因此把上限放到 2 MHz：宿主要 2 MHz 时实际约 1.1 MHz（约 2 倍提速），
 * 数据正确性用读回校验验证。
 */
#ifndef SWD_DEFAULT_HZ
#define SWD_DEFAULT_HZ 1000000UL
#endif
#ifndef SWD_MAX_HZ
#define SWD_MAX_HZ 2000000UL
#endif

void swd_set_clock(uint32_t hz)
{
    uint32_t half;

    if (hz == 0UL) {
        hz = SWD_DEFAULT_HZ; /* CMSIS-DAP: 0 表示默认频率 */
    }
    if (hz > SWD_MAX_HZ) {
        hz = SWD_MAX_HZ;
    }

    half = MAIN_Fosc / (2UL * hz);

    /*
     * 每条 SWD 半周期的固定开销（两次位操作 + 循环/调用）约 12 个时钟；
     * 每个“补延时”循环约 9 个时钟。仅做近似，宿主的 adapter speed 不需要精确。
     * 例: 45.1584MHz / 1MHz -> half=22 -> (22-12+4)/9 = 1 个延时循环；
     *     45.1584MHz / 2MHz -> half=11 <= 12 -> 不补延时（全速档）。
     */
    if (half <= 12UL) {
        swd_half_delay = 0;
    } else {
        half = (half - 12UL + 4UL) / 9UL;
        if (half > 255UL) {
            half = 255UL;
        }
        swd_half_delay = (uint8_t)half;
    }
}

void swj_sequence(uint16_t count, __xdata uint8_t *data)
{
    uint8_t val = 0;
    uint8_t n = 0;

    SWDIO_OUTPUT();
    while (count--) {
        if (n == 0u) {
            val = *data++;
            n = 8u;
        }
        SWD_WRITE_BIT(val & 1u);
        val >>= 1;
        n--;
    }
    SWD_SWDIO = 1;
}

void swd_sequence(uint8_t info, __xdata uint8_t *swdo, __xdata uint8_t *swdi)
{
    uint8_t n;
    uint8_t k;
    uint8_t val;
    uint8_t bit;

    n = info & 0x3Fu;
    if (n == 0u) {
        n = 64u;
    }

    if (info & 0x80u) {
        /* SWDIO 读入 */
        SWDIO_INPUT();
        while (n) {
            val = 0u;
            for (k = 8u; k && n; k--, n--) {
                SWD_READ_BIT(bit);
                val >>= 1;
                if (bit) {
                    val |= 0x80u;
                }
            }
            val >>= k;
            *swdi++ = val;
        }
    } else {
        /* SWDIO 输出 */
        SWDIO_OUTPUT();
        while (n) {
            val = *swdo++;
            for (k = 8u; k && n; k--, n--) {
                SWD_WRITE_BIT(val & 1u);
                val >>= 1;
            }
        }
        SWD_SWDIO = 1;
    }
}

uint8_t swd_transfer(uint8_t req, __data uint8_t *data)
{
    uint8_t ack;
    uint8_t i;
    uint8_t b;
#if !SWD_UNROLL
    uint8_t d; /* 只有逐位写路径用它；整字节展开时不需要（否则 SDCC 告警 85） */
#endif
    uint8_t parity;
    uint8_t val;

    /* ---- 请求相位：8 bit（start, APnDP, RnW, A2, A3, parity, stop, park） ---- */
    parity = 0u;
    for (i = 0u; i < 4u; i++) {
        parity ^= (req >> i) & 1u;
    }

    SWDIO_OUTPUT();
    val = (uint8_t)(0x81u | ((req & 0x0Fu) << 1) | ((parity & 1u) << 5));
#if SWD_UNROLL
    swd_b8_p = 0u;              /* 这里的奇偶位已在 val 里，宏的累加不使用 */
    SWD_WRITE_BYTE(val);
#else
    for (i = 0u; i < 8u; i++) {
        SWD_WRITE_BIT(val & 1u);
        val >>= 1;
    }
#endif

    /* ---- 释放 SWDIO，turnaround ---- */
    SWDIO_INPUT();
    for (i = 0u; i < swd_turnaround; i++) {
        SWD_CLK();
    }

    /* ---- ACK[2:0]（LSB first） ---- */
    ack = 0u;
    for (i = 0u; i < 3u; i++) {
        SWD_READ_BIT(b);
        ack |= (uint8_t)(b << i);
    }

    if (ack == DAP_TRANSFER_OK) {
        if (req & DAP_TRANSFER_RnW) {
            /* ---- 读数据：32 bit + parity ---- */
#if SWD_UNROLL
            swd_b8_p = 0u;
            SWD_READ_BYTE(data[0]);
            SWD_READ_BYTE(data[1]);
            SWD_READ_BYTE(data[2]);
            SWD_READ_BYTE(data[3]);
            SWD_READ_BIT(b);
            if ((swd_b8_p ^ b) & 1u) {
                ack = DAP_TRANSFER_ERROR;
            }
#else
            parity = 0u;
            val = 0u;
            for (i = 0u; i < 32u; i++) {
                SWD_READ_BIT(b);
                parity ^= b;
                val >>= 1;
                if (b) {
                    val |= 0x80u;
                }
                if ((i & 7u) == 7u) {
                    data[i >> 3] = val;
                    val = 0u;
                }
            }
            SWD_READ_BIT(b);
            if ((parity ^ b) & 1u) {
                ack = DAP_TRANSFER_ERROR;
            }
#endif
            for (i = 0u; i < swd_turnaround; i++) {
                SWD_CLK();
            }
            SWDIO_OUTPUT();
            SWD_SWDIO = 1;
        } else {
            /* ---- 写数据：turnaround 后 32 bit + parity ---- */
            for (i = 0u; i < swd_turnaround; i++) {
                SWD_CLK();
            }
            SWDIO_OUTPUT();
#if SWD_UNROLL
            swd_b8_p = 0u;
            SWD_WRITE_BYTE(data[0]);
            SWD_WRITE_BYTE(data[1]);
            SWD_WRITE_BYTE(data[2]);
            SWD_WRITE_BYTE(data[3]);
            SWD_WRITE_BIT(swd_b8_p & 1u);
#else
            parity = 0u;
            d = data[0];
            for (i = 0u; i < 32u; i++) {
                if ((i & 7u) == 0u && i != 0u) {
                    d = data[i >> 3];
                }
                b = d & 1u;
                d >>= 1;
                parity ^= b;
                SWD_WRITE_BIT(b);
            }
            SWD_WRITE_BIT(parity & 1u);
#endif
        }

        /* ---- idle cycles（SWDIO 保持低） ---- */
        i = swd_idle_cycles;
        if (i) {
            SWD_SWDIO = 0;
            while (i--) {
                SWD_CLK();
            }
            SWD_SWDIO = 1;
        }
        return ack;
    }

    if ((ack == DAP_TRANSFER_WAIT) || (ack == DAP_TRANSFER_FAULT)) {
        /* WAIT / FAULT：按 data_phase 补 dummy 数据相位 */
        if (swd_data_phase && (req & DAP_TRANSFER_RnW)) {
            for (i = 0u; i < 33u; i++) {
                SWD_CLK();
            }
        }
        for (i = 0u; i < swd_turnaround; i++) {
            SWD_CLK();
        }
        SWDIO_OUTPUT();
        if (swd_data_phase && !(req & DAP_TRANSFER_RnW)) {
            SWD_SWDIO = 0;
            for (i = 0u; i < 33u; i++) {
                SWD_CLK();
            }
        }
        SWD_SWDIO = 1;
        return ack;
    }

    /* 协议错误：back off 数据相位 */
    for (i = 0u; i < (uint8_t)(swd_turnaround + 33u); i++) {
        SWD_CLK();
    }
    SWDIO_OUTPUT();
    SWD_SWDIO = 1;
    return ack;
}

void swd_pins_write(uint8_t value, uint8_t select)
{
    if (select & 0x01u) {
        P3M0 |= BM_SWCLK;
        P3M1 &= (uint8_t)~BM_SWCLK;
        SWD_SWCLK = (value & 0x01u) ? 1 : 0;
    }
    if (select & 0x02u) {
        SWDIO_OUTPUT();
        SWD_SWDIO = (value & 0x02u) ? 1 : 0;
    }
    if (select & 0x80u) {
        P5M0 &= (uint8_t)~BM_NRESET;
        P5M1 &= (uint8_t)~BM_NRESET;
        PIN_NRESET = (value & 0x80u) ? 1 : 0;
    }
}

uint8_t swd_pins_read(void)
{
    uint8_t value = 0u;

    if (SWD_SWCLK) {
        value |= 0x01u;
    }
    if (SWD_SWDIO) {
        value |= 0x02u;
    }
    if (PIN_NRESET) {
        value |= 0x80u;
    }
    return value;
}

void swd_delay_us(uint32_t us)
{
    while (us--) {
        uint8_t n = (uint8_t)((MAIN_Fosc / 1000000UL) / 4UL);
        while (n--) {
            STC_NOP();
        }
    }
}

void swd_reset_target(void)
{
    PIN_NRESET = 0;       /* 拉低 */
    swd_delay_us(20000UL); /* 20ms */
    PIN_NRESET = 1;       /* 释放 */
    swd_delay_us(20000UL);
}

#if !DAP_LITE
/*==========================================================================
 * 命令层适配（仅完整镜像 stc-link）
 *
 * 命令层（dap/DAP.c）通过 SWJ_Sequence / SWD_Sequence / SWD_Transfer 访问
 * 物理层。这里把它们接到上面的位翻转实现，命令层不需要知道引脚细节。
 *
 * lite 镜像不链接完整命令层，三个适配入口与下面的软复位整个不编译
 * （DAP_LITE=1 时这段既不需要、也省 Flash）。
 *========================================================================*/

void SWJ_Sequence(uint32_t count, const uint8_t *data)
{
    swj_sequence((uint16_t)count, (__xdata uint8_t *)(void *)data);
}

void SWD_Sequence(uint32_t info, const uint8_t *swdo, uint8_t *swdi)
{
    swd_sequence((uint8_t)info, (__xdata uint8_t *)(void *)swdo,
                 (__xdata uint8_t *)(void *)swdi);
}

uint8_t SWD_Transfer(uint32_t request, uint32_t *data)
{
    uint8_t buf[4];
    uint8_t ack;

    /* 把命令层维护的时序参数同步给物理层（非重入，仅主循环调用） */
    swd_turnaround  = DAP_Data.swd_conf.turnaround;
    swd_data_phase  = DAP_Data.swd_conf.data_phase;
    swd_idle_cycles = DAP_Data.transfer.idle_cycles;

    if ((request & DAP_TRANSFER_RnW) != 0U) {
        ack = swd_transfer((uint8_t)request, buf);
        if ((ack == DAP_TRANSFER_OK) && (data != 0)) {
            *data = (uint32_t)buf[0] | ((uint32_t)buf[1] << 8) |
                    ((uint32_t)buf[2] << 16) | ((uint32_t)buf[3] << 24);
        }
    } else {
        if (data != 0) {
            buf[0] = (uint8_t)(*data);
            buf[1] = (uint8_t)(*data >> 8);
            buf[2] = (uint8_t)(*data >> 16);
            buf[3] = (uint8_t)(*data >> 24);
        } else {
            buf[0] = buf[1] = buf[2] = buf[3] = 0U;
        }
        ack = swd_transfer((uint8_t)request, buf);
    }
    return ack;
}

/*==========================================================================
 * 目标软复位（SYSRESETREQ）
 *
 * 主机要求拉低 nRESET 时（DAP_SWJ_Pins 或 DAP_ResetTarget），如果目标板没接
 * nRESET 线，光拉引脚等于什么都没发生。这里改用目标自己的复位控制器：通过
 * SWD 往 SCB->AIRCR 写 VECTKEY|SYSRESETREQ：
 *
 *     swd_write_word(0xE000ED0C, 0x05FA0004);
 *
 * 本工程的 SWD 层只有位级 SWD_Transfer，没有 MEM-AP 封装，所以这里自己走一遍
 * DP/AP 事务：DP 上电 → SELECT=AP0/bank0 → CSW=32 位 → TAR=地址 → DRW=数据。
 * 时序上不会和主机争用：DAP 命令在主循环里串行执行（main.c 的
 * chry_dap_handle），这段代码跑完之前主机发不出下一包；主机端在复位事件里
 * 会作废它缓存的 DP SELECT 与 AP CSW，每次传输前也会重写这些寄存器。
 *========================================================================*/

#define SWD_DP_ABORT          0x00u /* 写：清粘滞错误位 */
#define SWD_DP_CTRL_STAT      0x04u
#define SWD_DP_SELECT         0x08u
#define SWD_DP_RDBUFF         0x0Cu
#define SWD_AP_CSW            0x00u
#define SWD_AP_TAR            0x04u
#define SWD_AP_DRW            0x0Cu

#define SWD_CTRL_STAT_PWRUP   0x50000000UL /* CSYSPWRUPREQ | CDBGPWRUPREQ */
#define SWD_CTRL_STAT_ACK     0xA0000000UL /* CSYSPWRUPACK | CDBGPWRUPACK */
/* HPROT=0x23 | DeviceEn | SADDRINC | SIZE=32bit */
#define SWD_CSW_32BIT         0x23000052UL
/* STICKYERR | STICKYCMP | STICKYORUN | WDATAERR */
#define SWD_ABORT_CLEAR       0x0000001EUL

#define SWD_AIRCR             0xE000ED0CUL /* 目标 SCB->AIRCR */
#define SWD_AIRCR_SYSRESETREQ 0x05FA0004UL /* VECTKEY=0x05FA | SYSRESETREQ */

/* 一条 SWD 事务遇到 WAIT 时的重试次数。不用 DAP_Data.transfer.retry_count：
 * 本函数也可能在主机下发 DAP_TransferConfigure 之前被调到，那时它还是默认值。 */
#define SWD_XFER_RETRY        8u

/* 发一条 SWD 事务，WAIT 时重试；返回 ACK（DAP_TRANSFER_OK / WAIT / FAULT） */
static uint8_t swd_xfer_retry(uint32_t request, uint32_t *data)
{
    uint32_t retry = SWD_XFER_RETRY;
    uint8_t ack;

    do {
        ack = SWD_Transfer(request, data);
    } while ((ack == DAP_TRANSFER_WAIT) && (--retry != 0u));

    return ack;
}

/* DP 写：request = A[3:2]，APnDP=0、RnW=0 */
static uint8_t swd_dp_write(uint32_t addr, uint32_t value)
{
    return (swd_xfer_retry(addr & 0x0CUL, &value) == DAP_TRANSFER_OK) ? 1u : 0u;
}

/* DP 读：request = A[3:2]，APnDP=0、RnW=1 */
static uint8_t swd_dp_read(uint32_t addr, uint32_t *value)
{
    return (swd_xfer_retry((addr & 0x0CUL) | DAP_TRANSFER_RnW, value)
            == DAP_TRANSFER_OK) ? 1u : 0u;
}

/* AP 写：request = A[3:2]，APnDP=1、RnW=0。
 * 注意 DRW 的地址是 0x0C（A2=1、A3=1），所以 request = 0x0C|0x01 = 0x0D；
 * 写成 0x09 会落到 AP 地址 0x08，AIRCR 根本写不进去（这是之前的 bug）。
 * AP 写是 posted 的：写完必须读一次 DP RDBUFF —— 既等这次写完成，也让本次
 * AHB 访问产生的总线错误在下一拍暴露（错误会在下一条 AP 事务上以 FAULT ACK 出现）。 */
static uint8_t swd_ap_write(uint32_t addr, uint32_t value)
{
    uint32_t dummy;

    if (swd_xfer_retry((addr & 0x0CUL) | DAP_TRANSFER_APnDP, &value) != DAP_TRANSFER_OK) {
        return 0u;
    }
    if (swd_xfer_retry((SWD_DP_RDBUFF & 0x0CUL) | DAP_TRANSFER_RnW, &dummy)
        != DAP_TRANSFER_OK) {
        return 0u;
    }
    return 1u;
}

/* DP 上电（CSYSPWRUPREQ / CDBGPWRUPREQ）。主机连上后一般已经做过，但
 * DAP_ResetTarget 可能发生在 DAP_TransferConfigure 之前；这里读-改-写，保留
 * MASKLANE 等其它位。失败不致命：有些目标不实现这两个 ACK 位，照样能访问 AP。 */
static void swd_dp_power_up(void)
{
    uint32_t stat;
    uint32_t retry;

    if (!swd_dp_read(SWD_DP_CTRL_STAT, &stat)) {
        return;
    }
    if ((stat & SWD_CTRL_STAT_ACK) == SWD_CTRL_STAT_ACK) {
        return;
    }
    if (!swd_dp_write(SWD_DP_CTRL_STAT, stat | SWD_CTRL_STAT_PWRUP)) {
        return;
    }
    for (retry = 16u; retry != 0u; retry--) {
        if (!swd_dp_read(SWD_DP_CTRL_STAT, &stat)) {
            return;
        }
        if ((stat & SWD_CTRL_STAT_ACK) == SWD_CTRL_STAT_ACK) {
            return;
        }
    }
}

/* 通过 AP0 往目标地址空间写一个 32 位字。返回 1 = 写入被应答，0 = 没写进去
 *（没连接、目标不响应、或该地址不支持 32 位访问）。 */
uint8_t swd_write_word(uint32_t addr, uint32_t value)
{
    /* 主机可能已经把 SELECT 指到别的 AP/bank；本次固定用 AP0 bank0（AIRCR 在 AP0 上） */
    if (!swd_dp_write(SWD_DP_SELECT, 0u)) {
        return 0u;
    }

    swd_dp_power_up();

    if (!swd_ap_write(SWD_AP_CSW, SWD_CSW_32BIT)) {
        goto fault;
    }
    if (!swd_ap_write(SWD_AP_TAR, addr)) {
        goto fault;
    }
    if (!swd_ap_write(SWD_AP_DRW, value)) {
        goto fault;
    }
    return 1u;

fault:
    /* 访问失败时 DP 会置粘滞错误位；不清掉，主机下一次传输会直接拿到 FAULT。 */
    (void)swd_dp_write(SWD_DP_ABORT, SWD_ABORT_CLEAR);
    return 0u;
}

/* 主机要求复位目标时调用：发一次 SYSRESETREQ。
 * 返回 1 = 已经发出，0 = 没发（没连 SWD / 目标不响应），调用者据此决定是否退回拉引脚。 */
uint8_t swd_soft_reset_target(void)
{
    /* 只有 SWD 连接状态下才谈得上写 AIRCR；主机在连接前拉复位
     *（connect_mode=under-reset）时直接跳过。 */
    if (DAP_Data.debug_port != DAP_PORT_SWD) {
        return 0u;
    }
    return swd_write_word(SWD_AIRCR, SWD_AIRCR_SYSRESETREQ);
}
#endif /* !DAP_LITE */
