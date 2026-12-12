/*
 * STC-Link —— 板级初始化
 *
 * 只配置本固件用到的引脚：
 *   - LED（P3.6/P3.7）推挽输出、默认熄灭；
 *   - SWCLK/SWDIO（P3.2/P3.4）上电先高阻，DAP_Connect 时由 PORT_SWD_SETUP 切推挽；
 *   - NRESET（P5.4）准双向 + 锁存 1 = 弱上拉释放；
 *   - 完整镜像的 RTS/DTR（P3.3/P3.5）推挽输出、默认无效（高）。
 *
 * USB 引脚 P3.0/P3.1 由设备栈（usbdev/ 的 usb_dev_init）接管，这里不碰。
 */

#include "board.h"

/*
 * 1T 模式下，一轮 "NOP + NOP + 循环" 大约 12 个时钟；所以 1ms 的循环轮数
 * = MAIN_Fosc / 12000（45.1584MHz -> 3763 轮，24MHz -> 2000 轮）。
 * 主频变了不用改这里：换算按 MAIN_Fosc 自动跟着变。
 */
static void board_delay_loop(uint16_t n)
{
    uint16_t i = n;

    while (i--) {
        STC_NOP();
        STC_NOP();
    }
}

void board_delay_ms(uint16_t ms)
{
    while (ms--) {
        /* 1ms ≈ (MAIN_Fosc/12000) 轮 × 12 时钟 = MAIN_Fosc/1000 个时钟 */
        board_delay_loop((uint16_t)(MAIN_Fosc / 12000UL));
    }
}

/*
 * 芯片唯一 ID -> 序列号：纯 14 位十六进制芯片 ID（格式与理由见 board.h）。
 * 缓冲区放 __xdata：USB 字符串描述符与 DAP_Info 都会读它，用 __xdata 不占 IRAM。
 */
static __xdata char s_board_serial[32];

static void board_serial_build(void)
{
    static const char hexd[] = "0123456789ABCDEF";
    __xdata uint8_t *id = (__xdata uint8_t *)0xFDE0; /* CHIPID0..6 */
    uint8_t i;
    uint8_t n = 0u;
    uint8_t all00 = 1u;
    uint8_t allff = 1u;

    /* CHIPID 在扩展 SFR/xdata 映射区，访问前要 EAXFR=1（main 里已置过，幂等） */
    P_SW2 |= 0x80;

    for (i = 0u; i < 7u; i++) {
        if (id[i] != 0x00u) { all00 = 0u; }
        if (id[i] != 0xFFu) { allff = 0u; }
    }

    if (all00 || allff) {
        /* 读不到芯片 ID（空片/异常情况）：退回固定型号串，保证还能枚举 */
        static const char fallback[] = "STC8H8K64U";
        for (i = 0u; fallback[i] != '\0'; i++) {
            s_board_serial[n++] = fallback[i];
        }
    } else {
        for (i = 0u; i < 7u; i++) {
            s_board_serial[n++] = hexd[id[i] >> 4];
            s_board_serial[n++] = hexd[id[i] & 0x0Fu];
        }
    }
    s_board_serial[n] = '\0';
}

const char *board_serial(void)
{
    return s_board_serial;
}

void board_init(void)
{
    board_serial_build();

    /* ---- LED：推挽输出，默认熄灭 ---- */
    P3M0 |= (uint8_t)(BM_LED_DAP | BM_LED_UART);
    P3M1 &= (uint8_t)~(BM_LED_DAP | BM_LED_UART);
    LED_OFF(PIN_LED_DAP);
    LED_OFF(PIN_LED_UART);

#if DAP_VARIANT_CDC
    /* ---- CDC 桥流控脚：推挽输出，默认无效（高电平） ---- */
    P3M0 |= (uint8_t)(BM_RTS | BM_DTR);
    P3M1 &= (uint8_t)~(BM_RTS | BM_DTR);
    PIN_RTS = 1;
    PIN_DTR = 1;
#endif

    /* ---- SWCLK/SWDIO：先高阻、锁存 1，绝不驱动目标总线 ---- */
    PIN_SWCLK = 1;
    PIN_SWDIO = 1;
    P3M0 &= (uint8_t)~(BM_SWCLK | BM_SWDIO);
    P3M1 |= (uint8_t)(BM_SWCLK | BM_SWDIO);

    /* ---- NRESET：准双向 + 弱上拉（释放目标复位） ----
     * 目标板若自带 10k 上拉，两者并联更稳；没上拉也能读到高。 */
    PIN_NRESET = 1;
    P5M0 &= (uint8_t)~BM_NRESET;
    P5M1 &= (uint8_t)~BM_NRESET;
}
