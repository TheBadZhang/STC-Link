/*
 * STC-Link lite —— 3 MHz SWD 汇编快路径（紧凑循环版，仅 lite 镜像）
 *
 * 完整镜像使用 src/swd_fast.c 的全展开快路径；lite 镜像只有 12 KiB 预算，
 * 因此这里用循环复用 15-cycle beat：每个 SWCLK 周期固定 15 个 1T 时钟
 * （45.1584 MHz / 15 = 3.01056 MHz），低 8 / 高 7。
 *
 * 与完整快路径的差异：
 *   - SWDIO = P3.3（完整镜像为 P3.4），方向模式位 P3.3 = 0x08；
 *   - 只支持 turnaround = 1（lite 的 DAP_SWD_Configure 已固定为 1）；
 *   - 没有慢速回退：lite 的 swd_transfer() 全部走本路径；line reset /
 *     SWD_Sequence 仍用 swd_phys.c 的 C 位操作；
 *   - 写数据在低电平 cycle 1/2 更新 SWDIO（setup 6 clocks ≈133 ns，
 *     hold 9 clocks ≈199 ns）；读/ACK 在低电平 cycle 7 采样。
 *
 * 一个 OK 字 = 请求 8 + turnaround 1 + ACK 3 + turnaround/数据/奇偶 +
 * idle 2 = 48 clocks ≈15.9 µs；所有 beat（含 ACK、idle）共用同一
 * 15-clock 模板，所以整笔传输内 SWCLK 周期严格相等。
 *
 * 坏 ACK：ACK 第 3 拍后 cjne 跳到藏在后续高电平期里的 stub，只打了
 * 8+1+3=12 个 SWCLK 即返回；WAIT/FAULT 的 dummy 相位由 swd_phys.c 的
 * swd_finish_bad_ack() 收尾。
 *
 * 注意：本文件的 __asm 内注释只写 ASCII（SDCC 会把中文转成 \Uxxxx，
 * ASXXXX 长注释会崩溃）；`.rept`/`.macro` 结束符一律用 `.endm`。
 */

#include "swd_fast.h"

__data uint8_t swd_fast_reqbyte;
__data uint8_t swd_fast_d0;
__data uint8_t swd_fast_d1;
__data uint8_t swd_fast_d2;
__data uint8_t swd_fast_d3;
__data uint8_t swd_fast_parity;
__data uint8_t swd_fast_parity_rx;
__data uint8_t swd_fast_ack;

/* ==========================================================================
 * 写路径：请求 + ACK + 写数据 + 奇偶 + idle
 * ========================================================================== */
void swd_fast_write_xfer(void)
{
    __asm
        mov _swd_fast_ack, #0x01
        setb _P33
        orl _P3M0, #0x08
        anl _P3M1, #0xF7
        mov a, _swd_fast_reqbyte
        mov r7, #0x07

        ; request bits 0..6 (bit7 = park handled below)
    sfw_req_l:
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        nop
        nop
        nop
        djnz r7, sfw_req_l
        nop

        ; request bit7 (park=1) + release SWDIO in high phase
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        setb _P33
        anl _P3M0, #0xF7
        anl _P3M1, #0xF7
        .rept 3
        nop
        .endm

        ; turnaround beat; clear A for ACK
        clr _P32
        clr a
        .rept 6
        nop
        .endm
        setb _P32
        .rept 6
        nop
        .endm

        ; ACK bit0
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        .rept 5
        nop
        .endm

        ; ACK bit1
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        .rept 5
        nop
        .endm

        ; ACK bit2; OK loads d0 + r7=7, bad jumps to stub in turnaround
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        swap a
        rr a
        cjne a, #0x01, sfw_bad
        mov a, _swd_fast_d0
        mov r7, #0x07

        ; write-data turnaround with hidden bad-ACK stub
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        sjmp sfw_after_bad
    sfw_bad:
        mov _swd_fast_ack, a
        ret
    sfw_after_bad:
        setb _P33
        orl _P3M0, #0x08
        anl _P3M1, #0xF7

        ; data byte0 bits0..6
    sfw_d0_l:
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        nop
        nop
        nop
        djnz r7, sfw_d0_l
        nop

        ; data byte0 bit7 -> load d1, r7=7
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        mov a, _swd_fast_d1
        mov r7, #0x07
        .rept 4
        nop
        .endm

        ; data byte1 bits0..6
    sfw_d1_l:
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        nop
        nop
        nop
        djnz r7, sfw_d1_l
        nop

        ; data byte1 bit7 -> load d2, r7=7
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        mov a, _swd_fast_d2
        mov r7, #0x07
        .rept 4
        nop
        .endm

        ; data byte2 bits0..6
    sfw_d2_l:
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        nop
        nop
        nop
        djnz r7, sfw_d2_l
        nop

        ; data byte2 bit7 -> load d3, r7=7
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        mov a, _swd_fast_d3
        mov r7, #0x07
        .rept 4
        nop
        .endm

        ; data byte3 bits0..6
    sfw_d3_l:
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        nop
        nop
        nop
        djnz r7, sfw_d3_l
        nop

        ; data byte3 bit7 -> load parity
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        mov a, _swd_fast_parity
        .rept 5
        nop
        .endm

        ; parity beat + idle
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        mov r7, _swd_idle_cycles
        mov a, r7
        jz sfw_done
        clr _P33
        nop
        nop
    sfw_idle_l:
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        nop
        nop
        nop
        djnz r7, sfw_idle_l
        setb _P33
        ret
    sfw_done:
        setb _P33
        ret
    __endasm;
}

/* ==========================================================================
 * 读路径：请求 + ACK + 读数据 + 奇偶 + turnaround + idle
 * ========================================================================== */
void swd_fast_read_xfer(void)
{
    __asm
        mov _swd_fast_ack, #0x01
        mov _swd_fast_parity_rx, #0x00
        setb _P33
        orl _P3M0, #0x08
        anl _P3M1, #0xF7
        mov a, _swd_fast_reqbyte
        mov r7, #0x07

        ; request bits 0..6
    sfr_req_l:
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        nop
        nop
        nop
        djnz r7, sfr_req_l
        nop

        ; request bit7 (park=1) + release SWDIO
        clr _P32
        rrc a
        mov _P33, c
        .rept 5
        nop
        .endm
        setb _P32
        setb _P33
        anl _P3M0, #0xF7
        anl _P3M1, #0xF7
        .rept 3
        nop
        .endm

        ; turnaround beat; clear A for ACK
        clr _P32
        clr a
        .rept 6
        nop
        .endm
        setb _P32
        .rept 6
        nop
        .endm

        ; ACK bit0
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        .rept 5
        nop
        .endm

        ; ACK bit1
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        .rept 5
        nop
        .endm

        ; ACK bit2; OK clears A + r7=6 for 6 remaining bits of byte0
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        swap a
        rr a
        cjne a, #0x01, sfr_bad
        clr a
        mov r7, #0x06

        ; data byte0 bit0; high phase hides the bad-ACK stub
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        sjmp sfr_after_bad
    sfr_bad:
        mov _swd_fast_ack, a
        ret
    sfr_after_bad:
        nop
        nop

        ; data byte0 bits1..6
    sfr_b0_l:
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        nop
        nop
        djnz r7, sfr_b0_l
        nop

        ; data byte0 bit7 -> store d0, clear A, r7=7
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        mov _swd_fast_d0, a
        clr a
        mov r7, #0x07
        nop
        nop

        ; data byte1 bits0..6
    sfr_b1_l:
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        nop
        nop
        djnz r7, sfr_b1_l
        nop

        ; data byte1 bit7 -> store d1, clear A, r7=7
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        mov _swd_fast_d1, a
        clr a
        mov r7, #0x07
        nop
        nop

        ; data byte2 bits0..6
    sfr_b2_l:
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        nop
        nop
        djnz r7, sfr_b2_l
        nop

        ; data byte2 bit7 -> store d2, clear A, r7=7
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        mov _swd_fast_d2, a
        clr a
        mov r7, #0x07
        nop
        nop

        ; data byte3 bits0..6
    sfr_b3_l:
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        nop
        nop
        djnz r7, sfr_b3_l
        nop

        ; data byte3 bit7 -> store d3, clear A for parity
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        mov _swd_fast_d3, a
        clr a
        nop
        nop
        nop

        ; parity beat
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P33
        setb _P32
        rrc a
        mov _swd_fast_parity_rx, a
        .rept 4
        nop
        .endm

        ; post-read turnaround + idle
        clr _P32
        mov r7, _swd_idle_cycles
        mov a, r7
        .rept 5
        nop
        .endm
        setb _P32
        setb _P33
        orl _P3M0, #0x08
        anl _P3M1, #0xF7
        jz sfr_done
        clr _P33
        nop
    sfr_idle_l:
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        nop
        nop
        nop
        djnz r7, sfr_idle_l
        setb _P33
        ret
    sfr_done:
        ret
    __endasm;
}
