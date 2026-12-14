/*
 * STC-Link —— 3 MHz SWD 汇编快路径（仅完整镜像 stc-link）
 *
 * 背景
 * ====
 * 慢路径（swd_phys.c 的 swd_transfer）是 C 位翻转：每 bit 的循环、移位、
 * 延时循环与函数调用开销都要靠插 NOP 补时序，45.1584 MHz 下实际只能到
 * ~1 MHz（2 MHz 请求档约 1.7 MHz），而且低/高电平占空比明显失衡（实测
 * 1 MHz 档低 370 ns / 高 610 ns）。主机请求 3 MHz 时，C 路径已经无法
 * 用「插延时」得到接近 3 MHz 的时钟。
 *
 * 本文件给出 3 MHz 专用快路径：所有位时序用 8051 汇编写死，不经过 C
 * 循环、不查表、不逐位判断；指令条数就是时序。
 *
 * 时序（fosc = 45.1584 MHz，1T 8051，1 时钟 = 22.14 ns）
 * =====================================================
 *   每个 SWCLK 周期固定 15 个时钟：低 8 + 高 7，周期 332.16 ns
 *   => 实际 SWCLK = 45.1584 MHz / 15 = 3.01056 MHz（请求 3 MHz）。
 *
 *   每个「拍」（beat）都按同一模板排：
 *     cycle 0      clr  _P32        SWCLK 下降沿（周期起点）
 *     cycle 1..7   7 个 NOP         低电平 8 个时钟（含下降沿那条指令）
 *     cycle 8      setb _P32        SWCLK 上升沿（目标在此采样）
 *     cycle 9..14  6 个时钟槽       高电平 7 个时钟（到下一拍下降沿）
 *     cycle 15     下一拍 clr _P32
 *   请求 8 拍、转向、ACK 3 拍、数据 32 拍、奇偶 1 拍、读/写转向、idle 拍
 *   全部使用同一 15-cycle 模板，所以整笔传输内**每一个 SWCLK 周期都相等**，
 *   低/高电平也固定为 8/7（53.3% / 46.7%），没有 C 慢路径那种
 *   「低 370 ns / 高 610 ns」的占空比失衡。
 *
 *   写数据时 SWDIO 在高电平期的 cycle 13/14 才更新（上一个上升沿后保持
 *   6 个时钟 ≈ 133 ns，再留 9 个时钟 ≈ 199 ns 到下一个上升沿），给目标
 *   足够的 hold / setup；读数据在低电平期的 cycle 7 采样（下降沿后约
 *   7 个时钟 ≈ 155 ns，上升沿前 1 个时钟），与慢路径采样相位一致。
 *
 * 指令周期依据
 * ============
 *   STC8H8K64U 技术手册 §13.2「指令表」（p1023-1026）实测数据（仓库参考件：
 *   `stc8h-template/STC8H.pdf`）：
 *     NOP / CLR bit / SETB bit / MOV bit,C / MOV C,bit / RRC / SWAP / RR /
 *     CLR A / MOV direct,A / MOV A,direct / MOV direct,#data / XRL direct,A /
 *     ANL/ORL direct,#data / MOV DPTR,#data16                   = 1 时钟
 *     SJMP / LJMP / RET                                         = 3 时钟
 *     JMP @A+DPTR                                               = 4 时钟
 *     JZ / JNZ / CJNE A,#data（不跳转 / 跳转）                   = 1 / 3 时钟
 *     DJNZ（不跳转 / 跳转）                                     = 2 / 3 时钟
 *   （注：SDCC 自带 sdas8051 列表里的 [12]/[24] 周期列不是 STC8H 的 1T
 *    周期表，不能拿来核对本文件；我们按 STC8H 指令表逐条核算，并对生成的
 *    汇编列表按指令周期做了全路径模拟：48 clocks/字、相邻下降沿严格 15
 *    时钟、低 8 / 高 7、读/写数据与奇偶、坏 ACK 与 idle 0/1/2/5 均通过。）
 *
 *   ⚠ 内联汇编块里的注释只写 ASCII：SDCC 会把非 ASCII 字符转成很长的
 *     \Uxxxxxxxx 文本，ASXXXX 的注释行缓冲会溢出（实测 assembler 崩溃）。
 *
 * 控制流与「坏 ACK」桩
 * ====================
 *   正常路径上没有条件分支（除了 ACK 判断与 idle 循环）：
 *     - ACK 第 3 拍高电平期：rrc(9) + swap(10) + rr(11) + cjne(12)，
 *       ack==1（不跳转，1 时钟）时正好还剩 cycle 13/14 给读数据清 A 或
 *       给写路径补 2 个 NOP，下一拍仍从 cycle 15 开始。
 *     - ack!=1 时 cjne 跳转（3 时钟，12/13/14）到第一个数据拍高电平期
 *       里一个被 `sjmp` 跳过的小桩（mov _swd_fast_ack,a; ret）。桩放在
 *       后面 40 字节内，保证 CJNE 的 8 位相对偏移够用，同时 OK 路径用
 *       3 周期的 SJMP 跳过它、时序不变。
 *     - idle 循环用 DJNZ：跳转时 3 时钟（12/13/14），下一拍正好 15 周期；
 *       最后一次不跳转 2 时钟（12/13），cycle 14 收尾置 SWDIO=1 后返回。
 *   坏 ACK 在 ACK 第 3 拍后立即返回（只打了 8 请求 + 1 转向 + 3 ACK 共
 *   12 个 SWCLK），WAIT/FAULT 的 dummy 数据相位与协议错误退避由
 *   swd_phys.c 的 swd_finish_bad_ack() 用慢路径收尾。
 *
 * 说明
 * ====
 *   - 主机要求 turnaround != 1 时 swd_phys.c 不会调用本文件（回退慢路径），
 *     所以这里固定按 1 个 turnaround 拍写死。
 *   - idle_cycles 支持 0..255（__swd_idle_cycles 由 DAP_TransferConfigure
 *     设置；pyOCD 默认 2）。
 *   - 函数内没有任何 C 局部变量：SDCC 只生成 `_ar7.._ar0` 符号 equate 与
 *     末尾一条多余 ret，不会插入序言/收尾，也不动 _bp / SP；C 调用方按
 *     SDCC mcs51 ABI 自己保存活跃的 R 寄存器（实测会 push ar5..ar7），
 *     所以这里可以直接 clobber A/C/R7 并用 ret 返回。
 */

#include "config.h"
#include "board.h"
#include "swd_phys.h" /* 只用 swd_idle_cycles 的声明与 SWD 宏；__asm 里直接写 _符号 */
#include "swd_fast.h"

/* 写路径：数据字节与奇偶位由 C 侧准备；读路径：回复数据与奇偶位由汇编填。 */
__data uint8_t swd_fast_reqbyte;
__data uint8_t swd_fast_d0;
__data uint8_t swd_fast_d1;
__data uint8_t swd_fast_d2;
__data uint8_t swd_fast_d3;
__data uint8_t swd_fast_parity;
__data uint8_t swd_fast_parity_rx; /* 读：先当 32 位奇偶 XOR 累加器，末拍覆盖为采到的奇偶位 */
__data uint8_t swd_fast_ack;

/* ==========================================================================
 * 写路径（请求 + ACK + 写数据相位 + 奇偶位 + idle）
 * ========================================================================== */
void swd_fast_write_xfer(void)
{
    __asm
        ; 15-cycle write beat: fall at cycle0, rise at cycle8 (low8/high7).
        ; SWDIO for the next bit updates at cycle13/14 (6-cycle hold, 9-cycle setup).
        .macro W_TXBEAT
            clr _P32
            .rept 7
            nop
            .endm
            setb _P32
            .rept 4
            nop
            .endm
            rrc a
            mov _P34, c
        .endm

        ; Byte-boundary beat: sends bit7, loads next byte at cycle12 -> bit0 at 14.
        .macro W_TXLOAD dst
            clr _P32
            .rept 7
            nop
            .endm
            setb _P32
            .rept 3
            nop
            .endm
            mov a, dst
            rrc a
            mov _P34, c
        .endm

        ; Last data bit7: load parity bit at cycle12 for the parity beat.
        .macro W_TXPAR
            clr _P32
            .rept 7
            nop
            .endm
            setb _P32
            .rept 3
            nop
            .endm
            mov a, _swd_fast_parity
            rrc a
            mov _P34, c
        .endm

        ; Read beat for ACK: sample SWDIO at cycle7 (155ns after fall).
        .macro W_RXBEAT
            clr _P32
            .rept 6
            nop
            .endm
            mov c, _P34
            setb _P32
            rrc a
            .rept 5
            nop
            .endm
        .endm

        ; ACK beat0: clear A in low phase, sample ack0 at cycle7.
        .macro W_ACK0
            clr _P32
            clr a
            .rept 5
            nop
            .endm
            mov c, _P34
            setb _P32
            rrc a
            .rept 5
            nop
            .endm
        .endm

        ; ACK beat2: A=ack<<5; swap+rr -> ack. cjne not taken (OK)=1 cycle;
        ; taken (bad)=3 cycles -> stub in data bit0 high phase.
        .macro W_ACKLAST
            clr _P32
            .rept 6
            nop
            .endm
            mov c, _P34
            setb _P32
            rrc a
            swap a
            rr a
            cjne a, #0x01, w_bad_stub$
            nop
            nop
        .endm

        ; ---- Request phase ----
        mov _swd_fast_ack, #0x01       ; OK by default; bad-ACK stub overwrites
        setb _P34
        orl _P3M0, #0x10
        anl _P3M1, #0xEF
        mov a, _swd_fast_reqbyte
        rrc a
        mov _P34, c
        .rept 7                         ; bits 0..6; prepares bits 1..7
        W_TXBEAT
        .endm
        ; bit7 = park(1); explicit latch=1 then release SWDIO in high phase
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        setb _P34
        .rept 3
        nop
        .endm
        anl _P3M0, #0xEF
        anl _P3M1, #0xEF

        ; ---- Turnaround beat (1 SWCLK) ----
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        .rept 6
        nop
        .endm

        ; ---- ACK: 3 beats ----
        W_ACK0
        W_RXBEAT
        W_ACKLAST

        ; ---- Write-data turnaround beat: output enable + d0 bit0 at cycle14 ----
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        setb _P34
        orl _P3M0, #0x10
        anl _P3M1, #0xEF
        mov a, _swd_fast_d0
        rrc a
        mov _P34, c

        ; ---- Data bit0 beat; high phase holds the skipped bad-ACK stub ----
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        nop
        sjmp w_bad_skip$
    w_bad_stub$:
        mov _swd_fast_ack, a            ; A = ack[2:0] after swap+rr
        ret
    w_bad_skip$:
        rrc a
        mov _P34, c

        ; ---- 32 data bits + parity ----
        .rept 6                         ; byte0 bits1..6
        W_TXBEAT
        .endm
        W_TXLOAD _swd_fast_d1           ; byte0 bit7 -> load byte1
        .rept 7                         ; byte1 bits0..6
        W_TXBEAT
        .endm
        W_TXLOAD _swd_fast_d2           ; byte1 bit7 -> load byte2
        .rept 7                         ; byte2 bits0..6
        W_TXBEAT
        .endm
        W_TXLOAD _swd_fast_d3           ; byte2 bit7 -> load byte3
        .rept 7                         ; byte3 bits0..6
        W_TXBEAT
        .endm
        W_TXPAR                         ; byte3 bit7 -> load parity

        ; ---- Parity beat + idle ----
        ; High phase: load idle count; jz taken (3 cycles) to w_done$ at
        ; cycle14 (set SWDIO=1, ret). Idle!=0: clr SWDIO at 12, idle at 15.
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        mov r7, _swd_idle_cycles
        mov a, r7
        jz w_done$
        clr _P34
        nop
        nop
    w_idle$:
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        .rept 3
        nop
        .endm
        djnz r7, w_idle$                ; taken=3 cycles -> next beat still 15
        setb _P34
        ret
    w_done$:
        setb _P34
        ret
    __endasm;
}

/* ==========================================================================
 * 读路径（请求 + ACK + 读数据相位 + 奇偶位 + 转向 + idle）
 * ========================================================================== */
void swd_fast_read_xfer(void)
{
    __asm
        ; Request write beat (same shape as W_TXBEAT; separate macro name).
        .macro R_REQBEAT
            clr _P32
            .rept 7
            nop
            .endm
            setb _P32
            .rept 4
            nop
            .endm
            rrc a
            mov _P34, c
        .endm

        ; ACK beat0: clear A in low phase, sample ack0 at cycle7.
        .macro R_ACK0
            clr _P32
            clr a
            .rept 5
            nop
            .endm
            mov c, _P34
            setb _P32
            rrc a
            .rept 5
            nop
            .endm
        .endm

        ; Read beat: sample at cycle7, shift into A at cycle9.
        .macro R_RXBEAT
            clr _P32
            .rept 6
            nop
            .endm
            mov c, _P34
            setb _P32
            rrc a
            .rept 5
            nop
            .endm
        .endm

        ; Byte-boundary read beat: store byte, XOR parity, clear A.
        .macro R_RXSTORE dst
            clr _P32
            .rept 6
            nop
            .endm
            mov c, _P34
            setb _P32
            rrc a
            mov dst, a
            xrl _swd_fast_parity_rx, a
            clr a
            nop
            nop
        .endm

        ; ACK beat2: OK clears A at cycle13, NOP at 14; bad jumps to stub.
        .macro R_ACKLAST
            clr _P32
            .rept 6
            nop
            .endm
            mov c, _P34
            setb _P32
            rrc a
            swap a
            rr a
            cjne a, #0x01, r_bad_stub$
            clr a
            nop
        .endm

        ; ---- Request phase ----
        mov _swd_fast_ack, #0x01
        mov _swd_fast_parity_rx, #0x00  ; parity XOR accumulator before first beat
        setb _P34
        orl _P3M0, #0x10
        anl _P3M1, #0xEF
        mov a, _swd_fast_reqbyte
        rrc a
        mov _P34, c
        .rept 7
        R_REQBEAT
        .endm
        ; bit7 = park(1); explicit latch=1 then release SWDIO
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        setb _P34
        .rept 3
        nop
        .endm
        anl _P3M0, #0xEF
        anl _P3M1, #0xEF

        ; ---- Turnaround beat ----
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        .rept 6
        nop
        .endm

        ; ---- ACK: 3 beats ----
        R_ACK0
        R_RXBEAT
        R_ACKLAST

        ; ---- Data bit0 beat; high phase holds the skipped bad-ACK stub ----
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P34
        setb _P32
        rrc a
        sjmp r_bad_skip$
    r_bad_stub$:
        mov _swd_fast_ack, a
        ret
    r_bad_skip$:
        nop
        nop

        ; ---- 32 data bits ----
        .rept 6                         ; byte0 bits1..6
        R_RXBEAT
        .endm
        R_RXSTORE _swd_fast_d0
        .rept 7                         ; byte1 bits0..6
        R_RXBEAT
        .endm
        R_RXSTORE _swd_fast_d1
        .rept 7                         ; byte2 bits0..6
        R_RXBEAT
        .endm
        R_RXSTORE _swd_fast_d2
        .rept 7                         ; byte3 bits0..6
        R_RXBEAT
        .endm
        R_RXSTORE _swd_fast_d3

        ; ---- Parity beat: A cleared at byte store -> rrc gives parity<<7 ----
        clr _P32
        .rept 6
        nop
        .endm
        mov c, _P34
        setb _P32
        rrc a
        mov _swd_fast_parity_rx, a
        .rept 4
        nop
        .endm

        ; ---- Post-read turnaround + idle ----
        ; Low phase: load idle count into R7. High: output enable; jz (idle=0)
        ; jumps to r_done$; idle!=0: clr SWDIO at 13, first idle beat at 15.
        clr _P32
        mov r7, _swd_idle_cycles
        mov a, r7
        .rept 5
        nop
        .endm
        setb _P32
        setb _P34
        orl _P3M0, #0x10
        anl _P3M1, #0xEF
        jz r_done$
        clr _P34
        nop
    r_idle$:
        clr _P32
        .rept 7
        nop
        .endm
        setb _P32
        .rept 3
        nop
        .endm
        djnz r7, r_idle$
        setb _P34
        ret
    r_done$:
        ret
    __endasm;
}
