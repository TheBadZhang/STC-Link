/*
 * STC8H 特殊功能寄存器 (SFR) 定义 —— SDCC / MCS-51 版本
 *
 * 目标: STC8H8K64U (STC8H 系列) / SDCC mcs51
 *
 * 说明:
 *   - 寄存器用 SDCC 的 __sfr/__sbit + __at 定位语法声明
 *   - 直接地址访问的扩展寄存器 (0xFE00 以上) 用 volatile uint8_t/uint16_t
 *     __xdata 指针访问, 并保持地址不变
 *   - 基础类型用 <stdint.h>
 *   - NOP(n) 宏表用 SDCC 内联汇编
 *   - 所有位地址由寄存器地址 + 位号计算
 */

#ifndef STC8H_SFR_H
#define STC8H_SFR_H

#include "compiler.h"


/////////////////////////////////////////////////

//包含本头文件后,不用另外再包含"REG51.H"

__sfr __at (0x80) P0;
__sbit __at (0x80) P00;  // P0^0
__sbit __at (0x81) P01;  // P0^1
__sbit __at (0x82) P02;  // P0^2
__sbit __at (0x83) P03;  // P0^3
__sbit __at (0x84) P04;  // P0^4
__sbit __at (0x85) P05;  // P0^5
__sbit __at (0x86) P06;  // P0^6
__sbit __at (0x87) P07;  // P0^7

__sfr __at (0x81) SP;
__sfr __at (0x82) DPL;
__sfr __at (0x83) DPH;
__sfr __at (0x84) S4CON;
__sfr __at (0x85) S4BUF;
__sfr __at (0x87) PCON;

__sfr __at (0x88) TCON;
__sbit __at (0x8F) TF1;  // TCON^7
__sbit __at (0x8E) TR1;  // TCON^6
__sbit __at (0x8D) TF0;  // TCON^5
__sbit __at (0x8C) TR0;  // TCON^4
__sbit __at (0x8B) IE1;  // TCON^3
__sbit __at (0x8A) IT1;  // TCON^2
__sbit __at (0x89) IE0;  // TCON^1
__sbit __at (0x88) IT0;  // TCON^0

__sfr __at (0x89) TMOD;
__sfr __at (0x8A) TL0;
__sfr __at (0x8B) TL1;
__sfr __at (0x8C) TH0;
__sfr __at (0x8D) TH1;
__sfr __at (0x8E) AUXR;
__sfr __at (0x8F) INTCLKO;

__sfr __at (0x90) P1;
__sbit __at (0x90) P10;  // P1^0
__sbit __at (0x91) P11;  // P1^1
__sbit __at (0x92) P12;  // P1^2
__sbit __at (0x93) P13;  // P1^3
__sbit __at (0x94) P14;  // P1^4
__sbit __at (0x95) P15;  // P1^5
__sbit __at (0x96) P16;  // P1^6
__sbit __at (0x97) P17;  // P1^7

__sfr __at (0x91) P1M1;
__sfr __at (0x92) P1M0;
__sfr __at (0x93) P0M1;
__sfr __at (0x94) P0M0;
__sfr __at (0x95) P2M1;
__sfr __at (0x96) P2M0;

__sfr __at (0x98) SCON;
__sbit __at (0x9F) SM0;  // SCON^7
__sbit __at (0x9E) SM1;  // SCON^6
__sbit __at (0x9D) SM2;  // SCON^5
__sbit __at (0x9C) REN;  // SCON^4
__sbit __at (0x9B) TB8;  // SCON^3
__sbit __at (0x9A) RB8;  // SCON^2
__sbit __at (0x99) TI;  // SCON^1
__sbit __at (0x98) RI;  // SCON^0

__sfr __at (0x99) SBUF;
__sfr __at (0x9A) S2CON;
__sfr __at (0x9B) S2BUF;
__sfr __at (0x9D) IRCBAND;
__sfr __at (0x9E) LIRTRIM;
__sfr __at (0x9F) IRTRIM;

__sfr __at (0xA0) P2;
__sbit __at (0xA0) P20;  // P2^0
__sbit __at (0xA1) P21;  // P2^1
__sbit __at (0xA2) P22;  // P2^2
__sbit __at (0xA3) P23;  // P2^3
__sbit __at (0xA4) P24;  // P2^4
__sbit __at (0xA5) P25;  // P2^5
__sbit __at (0xA6) P26;  // P2^6
__sbit __at (0xA7) P27;  // P2^7

__sfr __at (0xA2) P_SW1;

__sfr __at (0xA8) IE;
__sbit __at (0xAF) EA;  // IE^7
__sbit __at (0xAE) ELVD;  // IE^6
__sbit __at (0xAD) EADC;  // IE^5
__sbit __at (0xAC) ES;  // IE^4
__sbit __at (0xAB) ET1;  // IE^3
__sbit __at (0xAA) EX1;  // IE^2
__sbit __at (0xA9) ET0;  // IE^1
__sbit __at (0xA8) EX0;  // IE^0

__sfr __at (0xA9) SADDR;
__sfr __at (0xAA) WKTCL;
__sfr __at (0xAB) WKTCH;
__sfr __at (0xAC) S3CON;
__sfr __at (0xAD) S3BUF;
__sfr __at (0xAE) TA;
__sfr __at (0xAF) IE2;

__sfr __at (0xB0) P3;
__sbit __at (0xB0) P30;  // P3^0
__sbit __at (0xB1) P31;  // P3^1
__sbit __at (0xB2) P32;  // P3^2
__sbit __at (0xB3) P33;  // P3^3
__sbit __at (0xB4) P34;  // P3^4
__sbit __at (0xB5) P35;  // P3^5
__sbit __at (0xB6) P36;  // P3^6
__sbit __at (0xB7) P37;  // P3^7

__sbit __at (0xB7) RD;  // P3^7
__sbit __at (0xB6) WR;  // P3^6
__sbit __at (0xB5) T1;  // P3^5
__sbit __at (0xB4) T0;  // P3^4
__sbit __at (0xB3) INT1;  // P3^3
__sbit __at (0xB2) INT0;  // P3^2
__sbit __at (0xB1) TXD;  // P3^1
__sbit __at (0xB0) RXD;  // P3^0

__sfr __at (0xB1) P3M1;
__sfr __at (0xB2) P3M0;
__sfr __at (0xB3) P4M1;
__sfr __at (0xB4) P4M0;
__sfr __at (0xB5) IP2;
__sfr __at (0xB6) IP2H;
__sfr __at (0xB7) IPH;

__sfr __at (0xB8) IP;
__sbit __at (0xBF) PPCA;  // IP^7
__sbit __at (0xBE) PLVD;  // IP^6
__sbit __at (0xBD) PADC;  // IP^5
__sbit __at (0xBC) PS;  // IP^4
__sbit __at (0xBB) PT1;  // IP^3
__sbit __at (0xBA) PX1;  // IP^2
__sbit __at (0xB9) PT0;  // IP^1
__sbit __at (0xB8) PX0;  // IP^0

__sfr __at (0xB9) SADEN;
__sfr __at (0xBA) P_SW2;
__sfr __at (0xBC) ADC_CONTR;
__sfr __at (0xBD) ADC_RES;
__sfr __at (0xBE) ADC_RESL;

__sfr __at (0xC0) P4;
__sbit __at (0xC0) P40;  // P4^0
__sbit __at (0xC1) P41;  // P4^1
__sbit __at (0xC2) P42;  // P4^2
__sbit __at (0xC3) P43;  // P4^3
__sbit __at (0xC4) P44;  // P4^4
__sbit __at (0xC5) P45;  // P4^5
__sbit __at (0xC6) P46;  // P4^6
__sbit __at (0xC7) P47;  // P4^7

__sfr __at (0xC1) WDT_CONTR;
__sfr __at (0xC2) IAP_DATA;
__sfr __at (0xC3) IAP_ADDRH;
__sfr __at (0xC4) IAP_ADDRL;
__sfr __at (0xC5) IAP_CMD;
__sfr __at (0xC6) IAP_TRIG;
__sfr __at (0xC7) IAP_CONTR;

__sfr __at (0xC8) P5;
__sbit __at (0xC8) P50;  // P5^0
__sbit __at (0xC9) P51;  // P5^1
__sbit __at (0xCA) P52;  // P5^2
__sbit __at (0xCB) P53;  // P5^3
__sbit __at (0xCC) P54;  // P5^4
__sbit __at (0xCD) P55;  // P5^5
__sbit __at (0xCE) P56;  // P5^6
__sbit __at (0xCF) P57;  // P5^7

__sfr __at (0xC9) P5M1;
__sfr __at (0xCA) P5M0;
__sfr __at (0xCB) P6M1;
__sfr __at (0xCC) P6M0;
__sfr __at (0xCD) SPSTAT;
__sfr __at (0xCE) SPCTL;
__sfr __at (0xCF) SPDAT;

__sfr __at (0xD0) PSW;
__sbit __at (0xD7) CY;  // PSW^7
__sbit __at (0xD6) AC;  // PSW^6
__sbit __at (0xD5) F0;  // PSW^5
__sbit __at (0xD4) RS1;  // PSW^4
__sbit __at (0xD3) RS0;  // PSW^3
__sbit __at (0xD2) OV;  // PSW^2
__sbit __at (0xD1) F1;  // PSW^1
__sbit __at (0xD0) P;  // PSW^0

__sfr __at (0xD1) T4T3M;
__sfr __at (0xD2) T4H;
__sfr __at (0xD3) T4L;
__sfr __at (0xD4) T3H;
__sfr __at (0xD5) T3L;
__sfr __at (0xD6) T2H;
__sfr __at (0xD7) T2L;

__sfr __at (0xD1) T3T4M;
__sfr __at (0xD2) TH4;
__sfr __at (0xD3) TL4;
__sfr __at (0xD4) TH3;
__sfr __at (0xD5) TL3;
__sfr __at (0xD6) TH2;
__sfr __at (0xD7) TL2;

__sfr __at (0xDC) USBCLK;
__sfr __at (0xDC) PLLCR;
__sfr __at (0xDD) MDU32SR;
__sfr __at (0xDE) ADCCFG;
__sfr __at (0xDF) IP3;
__sfr __at (0xE0) ACC;
__sfr __at (0xE1) P7M1;
__sfr __at (0xE2) P7M0;
__sfr __at (0xE3) DPS;
__sfr __at (0xE4) DPL1;
__sfr __at (0xE5) DPH1;
__sfr __at (0xE6) CMPCR1;
__sfr __at (0xE7) CMPCR2;

__sfr __at (0xE8) P6;
__sbit __at (0xE8) P60;  // P6^0
__sbit __at (0xE9) P61;  // P6^1
__sbit __at (0xEA) P62;  // P6^2
__sbit __at (0xEB) P63;  // P6^3
__sbit __at (0xEC) P64;  // P6^4
__sbit __at (0xED) P65;  // P6^5
__sbit __at (0xEE) P66;  // P6^6
__sbit __at (0xEF) P67;  // P6^7

__sfr __at (0xEC) USBDAT;
__sfr __at (0xED) MDU32CR;
__sfr __at (0xEE) IP3H;
__sfr __at (0xEF) AUXINTIF;
__sfr __at (0xF0) B;
__sfr __at (0xF4) USBCON;
__sfr __at (0xF5) IAP_TPS;

__sfr __at (0xF8) P7;
__sbit __at (0xF8) P70;  // P7^0
__sbit __at (0xF9) P71;  // P7^1
__sbit __at (0xFA) P72;  // P7^2
__sbit __at (0xFB) P73;  // P7^3
__sbit __at (0xFC) P74;  // P7^4
__sbit __at (0xFD) P75;  // P7^5
__sbit __at (0xFE) P76;  // P7^6
__sbit __at (0xFF) P77;  // P7^7

__sfr __at (0xFC) USBADR;
__sfr __at (0xFF) RSTCFG;

//如下特殊功能寄存器位于扩展RAM区域
//访问这些寄存器,需先将P_SW2的BIT7设置为1,才可正常读写

/////////////////////////////////////////////////
//FF00H-FFFFH
/////////////////////////////////////////////////



/////////////////////////////////////////////////
//FE00H-FEFFH
/////////////////////////////////////////////////

#define     CLKSEL                  (*(volatile uint8_t __xdata *)0xfe00)
#define     CLKDIV                  (*(volatile uint8_t __xdata *)0xfe01)
#define     HIRCCR                  (*(volatile uint8_t __xdata *)0xfe02)
#define     XOSCCR                  (*(volatile uint8_t __xdata *)0xfe03)
#define     IRC32KCR                (*(volatile uint8_t __xdata *)0xfe04)
#define     MCLKOCR                 (*(volatile uint8_t __xdata *)0xfe05)
#define     IRCDB                   (*(volatile uint8_t __xdata *)0xfe06)
#define     IRC48MCR                (*(volatile uint8_t __xdata *)0xfe07)
#define     X32KCR                  (*(volatile uint8_t __xdata *)0xfe08)
#define     HSCLKDIV                (*(volatile uint8_t __xdata *)0xfe0b)

#define     P0PU                    (*(volatile uint8_t __xdata *)0xfe10)
#define     P1PU                    (*(volatile uint8_t __xdata *)0xfe11)
#define     P2PU                    (*(volatile uint8_t __xdata *)0xfe12)
#define     P3PU                    (*(volatile uint8_t __xdata *)0xfe13)
#define     P4PU                    (*(volatile uint8_t __xdata *)0xfe14)
#define     P5PU                    (*(volatile uint8_t __xdata *)0xfe15)
#define     P6PU                    (*(volatile uint8_t __xdata *)0xfe16)
#define     P7PU                    (*(volatile uint8_t __xdata *)0xfe17)
#define     P0NCS                   (*(volatile uint8_t __xdata *)0xfe18)
#define     P1NCS                   (*(volatile uint8_t __xdata *)0xfe19)
#define     P2NCS                   (*(volatile uint8_t __xdata *)0xfe1a)
#define     P3NCS                   (*(volatile uint8_t __xdata *)0xfe1b)
#define     P4NCS                   (*(volatile uint8_t __xdata *)0xfe1c)
#define     P5NCS                   (*(volatile uint8_t __xdata *)0xfe1d)
#define     P6NCS                   (*(volatile uint8_t __xdata *)0xfe1e)
#define     P7NCS                   (*(volatile uint8_t __xdata *)0xfe1f)
#define     P0SR                    (*(volatile uint8_t __xdata *)0xfe20)
#define     P1SR                    (*(volatile uint8_t __xdata *)0xfe21)
#define     P2SR                    (*(volatile uint8_t __xdata *)0xfe22)
#define     P3SR                    (*(volatile uint8_t __xdata *)0xfe23)
#define     P4SR                    (*(volatile uint8_t __xdata *)0xfe24)
#define     P5SR                    (*(volatile uint8_t __xdata *)0xfe25)
#define     P6SR                    (*(volatile uint8_t __xdata *)0xfe26)
#define     P7SR                    (*(volatile uint8_t __xdata *)0xfe27)
#define     P0DR                    (*(volatile uint8_t __xdata *)0xfe28)
#define     P1DR                    (*(volatile uint8_t __xdata *)0xfe29)
#define     P2DR                    (*(volatile uint8_t __xdata *)0xfe2a)
#define     P3DR                    (*(volatile uint8_t __xdata *)0xfe2b)
#define     P4DR                    (*(volatile uint8_t __xdata *)0xfe2c)
#define     P5DR                    (*(volatile uint8_t __xdata *)0xfe2d)
#define     P6DR                    (*(volatile uint8_t __xdata *)0xfe2e)
#define     P7DR                    (*(volatile uint8_t __xdata *)0xfe2f)
#define     P0IE                    (*(volatile uint8_t __xdata *)0xfe30)
#define     P1IE                    (*(volatile uint8_t __xdata *)0xfe31)
#define     P2IE                    (*(volatile uint8_t __xdata *)0xfe32)
#define     P3IE                    (*(volatile uint8_t __xdata *)0xfe33)
#define     P4IE                    (*(volatile uint8_t __xdata *)0xfe34)
#define     P5IE                    (*(volatile uint8_t __xdata *)0xfe35)
#define     P6IE                    (*(volatile uint8_t __xdata *)0xfe36)
#define     P7IE                    (*(volatile uint8_t __xdata *)0xfe37)

#define     LCMIFCFG                (*(volatile uint8_t __xdata *)0xfe50)
#define     LCMIFCFG2               (*(volatile uint8_t __xdata *)0xfe51)
#define     LCMIFCR                 (*(volatile uint8_t __xdata *)0xfe52)
#define     LCMIFSTA                (*(volatile uint8_t __xdata *)0xfe53)
#define     LCMIFDATL               (*(volatile uint8_t __xdata *)0xfe54)
#define     LCMIFDATH               (*(volatile uint8_t __xdata *)0xfe55)

#define     RTCCR                   (*(volatile uint8_t __xdata *)0xfe60)
#define     RTCCFG                  (*(volatile uint8_t __xdata *)0xfe61)
#define     RTCIEN                  (*(volatile uint8_t __xdata *)0xfe62)
#define     RTCIF                   (*(volatile uint8_t __xdata *)0xfe63)
#define     ALAHOUR                 (*(volatile uint8_t __xdata *)0xfe64)
#define     ALAMIN                  (*(volatile uint8_t __xdata *)0xfe65)
#define     ALASEC                  (*(volatile uint8_t __xdata *)0xfe66)
#define     ALASSEC                 (*(volatile uint8_t __xdata *)0xfe67)
#define     INIYEAR                 (*(volatile uint8_t __xdata *)0xfe68)
#define     INIMONTH                (*(volatile uint8_t __xdata *)0xfe69)
#define     INIDAY                  (*(volatile uint8_t __xdata *)0xfe6a)
#define     INIHOUR                 (*(volatile uint8_t __xdata *)0xfe6b)
#define     INIMIN                  (*(volatile uint8_t __xdata *)0xfe6c)
#define     INISEC                  (*(volatile uint8_t __xdata *)0xfe6d)
#define     INISSEC                 (*(volatile uint8_t __xdata *)0xfe6e)
#define     YEAR                    (*(volatile uint8_t __xdata *)0xfe70)
#define     MONTH                   (*(volatile uint8_t __xdata *)0xfe71)
#define     DAY                     (*(volatile uint8_t __xdata *)0xfe72)
#define     HOUR                    (*(volatile uint8_t __xdata *)0xfe73)
#define     MIN                     (*(volatile uint8_t __xdata *)0xfe74)
#define     SEC                     (*(volatile uint8_t __xdata *)0xfe75)
#define     SSEC                    (*(volatile uint8_t __xdata *)0xfe76)

#define     T11CR                   (*(volatile uint8_t __xdata *)0xfe78)
#define     T11PS                   (*(volatile uint8_t __xdata *)0xfe79)
#define     T11H                    (*(volatile uint8_t __xdata *)0xfe7a)
#define     T11L                    (*(volatile uint8_t __xdata *)0xfe7b)

#define     I2CCFG                  (*(volatile uint8_t __xdata *)0xfe80)
#define     I2CMSCR                 (*(volatile uint8_t __xdata *)0xfe81)
#define     I2CMSST                 (*(volatile uint8_t __xdata *)0xfe82)
#define     I2CSLCR                 (*(volatile uint8_t __xdata *)0xfe83)
#define     I2CSLST                 (*(volatile uint8_t __xdata *)0xfe84)
#define     I2CSLADR                (*(volatile uint8_t __xdata *)0xfe85)
#define     I2CTXD                  (*(volatile uint8_t __xdata *)0xfe86)
#define     I2CRXD                  (*(volatile uint8_t __xdata *)0xfe87)
#define     I2CMSAUX                (*(volatile uint8_t __xdata *)0xfe88)

#define     SPFUNC                  (*(volatile uint8_t __xdata *)0xfe98)
#define     RSTFLAG                 (*(volatile uint8_t __xdata *)0xfe99)

#define     TM2PS                   (*(volatile uint8_t __xdata *)0xfea2)
#define     TM3PS                   (*(volatile uint8_t __xdata *)0xfea3)
#define     TM4PS                   (*(volatile uint8_t __xdata *)0xfea4)
#define     ADCTIM                  (*(volatile uint8_t __xdata *)0xfea8)
#define     T3T4PIN                 (*(volatile uint8_t __xdata *)0xfeac)
#define     ADCEXCFG                (*(volatile uint8_t __xdata *)0xfead)
#define     CMPEXCFG                (*(volatile uint8_t __xdata *)0xfeae)

#define     PWM1_ETRPS              (*(volatile uint8_t __xdata *)0xfeb0)
#define     PWM1_ENO                (*(volatile uint8_t __xdata *)0xfeb1)
#define     PWM1_PS                 (*(volatile uint8_t __xdata *)0xfeb2)
#define     PWM1_IOAUX              (*(volatile uint8_t __xdata *)0xfeb3)
#define     PWM2_ETRPS              (*(volatile uint8_t __xdata *)0xfeb4)
#define     PWM2_ENO                (*(volatile uint8_t __xdata *)0xfeb5)
#define     PWM2_PS                 (*(volatile uint8_t __xdata *)0xfeb6)
#define     PWM2_IOAUX              (*(volatile uint8_t __xdata *)0xfeb7)
#define     PWM1_CR1                (*(volatile uint8_t __xdata *)0xfec0)
#define     PWM1_CR2                (*(volatile uint8_t __xdata *)0xfec1)
#define     PWM1_SMCR               (*(volatile uint8_t __xdata *)0xfec2)
#define     PWM1_ETR                (*(volatile uint8_t __xdata *)0xfec3)
#define     PWM1_IER                (*(volatile uint8_t __xdata *)0xfec4)
#define     PWM1_SR1                (*(volatile uint8_t __xdata *)0xfec5)
#define     PWM1_SR2                (*(volatile uint8_t __xdata *)0xfec6)
#define     PWM1_EGR                (*(volatile uint8_t __xdata *)0xfec7)
#define     PWM1_CCMR1              (*(volatile uint8_t __xdata *)0xfec8)
#define     PWM1_CCMR2              (*(volatile uint8_t __xdata *)0xfec9)
#define     PWM1_CCMR3              (*(volatile uint8_t __xdata *)0xfeca)
#define     PWM1_CCMR4              (*(volatile uint8_t __xdata *)0xfecb)
#define     PWM1_CCER1              (*(volatile uint8_t __xdata *)0xfecc)
#define     PWM1_CCER2              (*(volatile uint8_t __xdata *)0xfecd)
#define     PWM1_CNTR               (*(volatile uint16_t __xdata *)0xfece)
#define     PWM1_CNTRH              (*(volatile uint8_t __xdata *)0xfece)
#define     PWM1_CNTRL              (*(volatile uint8_t __xdata *)0xfecf)
#define     PWM1_PSCR               (*(volatile uint16_t __xdata *)0xfed0)
#define     PWM1_PSCRH              (*(volatile uint8_t __xdata *)0xfed0)
#define     PWM1_PSCRL              (*(volatile uint8_t __xdata *)0xfed1)
#define     PWM1_ARR                (*(volatile uint16_t __xdata *)0xfed2)
#define     PWM1_ARRH               (*(volatile uint8_t __xdata *)0xfed2)
#define     PWM1_ARRL               (*(volatile uint8_t __xdata *)0xfed3)
#define     PWM1_RCR                (*(volatile uint8_t __xdata *)0xfed4)
#define     PWM1_CCR1               (*(volatile uint16_t __xdata *)0xfed5)
#define     PWM1_CCR1H              (*(volatile uint8_t __xdata *)0xfed5)
#define     PWM1_CCR1L              (*(volatile uint8_t __xdata *)0xfed6)
#define     PWM1_CCR2               (*(volatile uint16_t __xdata *)0xfed7)
#define     PWM1_CCR2H              (*(volatile uint8_t __xdata *)0xfed7)
#define     PWM1_CCR2L              (*(volatile uint8_t __xdata *)0xfed8)
#define     PWM1_CCR3               (*(volatile uint16_t __xdata *)0xfed9)
#define     PWM1_CCR3H              (*(volatile uint8_t __xdata *)0xfed9)
#define     PWM1_CCR3L              (*(volatile uint8_t __xdata *)0xfeda)
#define     PWM1_CCR4               (*(volatile uint16_t __xdata *)0xfedb)
#define     PWM1_CCR4H              (*(volatile uint8_t __xdata *)0xfedb)
#define     PWM1_CCR4L              (*(volatile uint8_t __xdata *)0xfedc)
#define     PWM1_BKR                (*(volatile uint8_t __xdata *)0xfedd)
#define     PWM1_DTR                (*(volatile uint8_t __xdata *)0xfede)
#define     PWM1_OISR               (*(volatile uint8_t __xdata *)0xfedf)
#define     PWM2_CR1                (*(volatile uint8_t __xdata *)0xfee0)
#define     PWM2_CR2                (*(volatile uint8_t __xdata *)0xfee1)
#define     PWM2_SMCR               (*(volatile uint8_t __xdata *)0xfee2)
#define     PWM2_ETR                (*(volatile uint8_t __xdata *)0xfee3)
#define     PWM2_IER                (*(volatile uint8_t __xdata *)0xfee4)
#define     PWM2_SR1                (*(volatile uint8_t __xdata *)0xfee5)
#define     PWM2_SR2                (*(volatile uint8_t __xdata *)0xfee6)
#define     PWM2_EGR                (*(volatile uint8_t __xdata *)0xfee7)
#define     PWM2_CCMR1              (*(volatile uint8_t __xdata *)0xfee8)
#define     PWM2_CCMR2              (*(volatile uint8_t __xdata *)0xfee9)
#define     PWM2_CCMR3              (*(volatile uint8_t __xdata *)0xfeea)
#define     PWM2_CCMR4              (*(volatile uint8_t __xdata *)0xfeeb)
#define     PWM2_CCER1              (*(volatile uint8_t __xdata *)0xfeec)
#define     PWM2_CCER2              (*(volatile uint8_t __xdata *)0xfeed)
#define     PWM2_CNTR               (*(volatile uint16_t __xdata *)0xfeee)
#define     PWM2_CNTRH              (*(volatile uint8_t __xdata *)0xfeee)
#define     PWM2_CNTRL              (*(volatile uint8_t __xdata *)0xfeef)
#define     PWM2_PSCR               (*(volatile uint16_t __xdata *)0xfef0)
#define     PWM2_PSCRH              (*(volatile uint8_t __xdata *)0xfef0)
#define     PWM2_PSCRL              (*(volatile uint8_t __xdata *)0xfef1)
#define     PWM2_ARR                (*(volatile uint16_t __xdata *)0xfef2)
#define     PWM2_ARRH               (*(volatile uint8_t __xdata *)0xfef2)
#define     PWM2_ARRL               (*(volatile uint8_t __xdata *)0xfef3)
#define     PWM2_RCR                (*(volatile uint8_t __xdata *)0xfef4)
#define     PWM2_CCR1               (*(volatile uint16_t __xdata *)0xfef5)
#define     PWM2_CCR1H              (*(volatile uint8_t __xdata *)0xfef5)
#define     PWM2_CCR1L              (*(volatile uint8_t __xdata *)0xfef6)
#define     PWM2_CCR2               (*(volatile uint16_t __xdata *)0xfef7)
#define     PWM2_CCR2H              (*(volatile uint8_t __xdata *)0xfef7)
#define     PWM2_CCR2L              (*(volatile uint8_t __xdata *)0xfef8)
#define     PWM2_CCR3               (*(volatile uint16_t __xdata *)0xfef9)
#define     PWM2_CCR3H              (*(volatile uint8_t __xdata *)0xfef9)
#define     PWM2_CCR3L              (*(volatile uint8_t __xdata *)0xfefa)
#define     PWM2_CCR4               (*(volatile uint16_t __xdata *)0xfefb)
#define     PWM2_CCR4H              (*(volatile uint8_t __xdata *)0xfefb)
#define     PWM2_CCR4L              (*(volatile uint8_t __xdata *)0xfefc)
#define     PWM2_BKR                (*(volatile uint8_t __xdata *)0xfefd)
#define     PWM2_DTR                (*(volatile uint8_t __xdata *)0xfefe)
#define     PWM2_OISR               (*(volatile uint8_t __xdata *)0xfeff)

#define     PWMA_ETRPS              (*(volatile uint8_t __xdata *)0xfeb0)
#define     PWMA_ENO                (*(volatile uint8_t __xdata *)0xfeb1)
#define     PWMA_PS                 (*(volatile uint8_t __xdata *)0xfeb2)
#define     PWMA_IOAUX              (*(volatile uint8_t __xdata *)0xfeb3)
#define     PWMB_ETRPS              (*(volatile uint8_t __xdata *)0xfeb4)
#define     PWMB_ENO                (*(volatile uint8_t __xdata *)0xfeb5)
#define     PWMB_PS                 (*(volatile uint8_t __xdata *)0xfeb6)
#define     PWMB_IOAUX              (*(volatile uint8_t __xdata *)0xfeb7)
#define     PWMA_CR1                (*(volatile uint8_t __xdata *)0xfec0)
#define     PWMA_CR2                (*(volatile uint8_t __xdata *)0xfec1)
#define     PWMA_SMCR               (*(volatile uint8_t __xdata *)0xfec2)
#define     PWMA_ETR                (*(volatile uint8_t __xdata *)0xfec3)
#define     PWMA_IER                (*(volatile uint8_t __xdata *)0xfec4)
#define     PWMA_SR1                (*(volatile uint8_t __xdata *)0xfec5)
#define     PWMA_SR2                (*(volatile uint8_t __xdata *)0xfec6)
#define     PWMA_EGR                (*(volatile uint8_t __xdata *)0xfec7)
#define     PWMA_CCMR1              (*(volatile uint8_t __xdata *)0xfec8)
#define     PWMA_CCMR2              (*(volatile uint8_t __xdata *)0xfec9)
#define     PWMA_CCMR3              (*(volatile uint8_t __xdata *)0xfeca)
#define     PWMA_CCMR4              (*(volatile uint8_t __xdata *)0xfecb)
#define     PWMA_CCER1              (*(volatile uint8_t __xdata *)0xfecc)
#define     PWMA_CCER2              (*(volatile uint8_t __xdata *)0xfecd)
#define     PWMA_CNTR               (*(volatile uint16_t __xdata *)0xfece)
#define     PWMA_CNTRH              (*(volatile uint8_t __xdata *)0xfece)
#define     PWMA_CNTRL              (*(volatile uint8_t __xdata *)0xfecf)
#define     PWMA_PSCR               (*(volatile uint16_t __xdata *)0xfed0)
#define     PWMA_PSCRH              (*(volatile uint8_t __xdata *)0xfed0)
#define     PWMA_PSCRL              (*(volatile uint8_t __xdata *)0xfed1)
#define     PWMA_ARR                (*(volatile uint16_t __xdata *)0xfed2)
#define     PWMA_ARRH               (*(volatile uint8_t __xdata *)0xfed2)
#define     PWMA_ARRL               (*(volatile uint8_t __xdata *)0xfed3)
#define     PWMA_RCR                (*(volatile uint8_t __xdata *)0xfed4)
#define     PWMA_CCR1               (*(volatile uint16_t __xdata *)0xfed5)
#define     PWMA_CCR1H              (*(volatile uint8_t __xdata *)0xfed5)
#define     PWMA_CCR1L              (*(volatile uint8_t __xdata *)0xfed6)
#define     PWMA_CCR2               (*(volatile uint16_t __xdata *)0xfed7)
#define     PWMA_CCR2H              (*(volatile uint8_t __xdata *)0xfed7)
#define     PWMA_CCR2L              (*(volatile uint8_t __xdata *)0xfed8)
#define     PWMA_CCR3               (*(volatile uint16_t __xdata *)0xfed9)
#define     PWMA_CCR3H              (*(volatile uint8_t __xdata *)0xfed9)
#define     PWMA_CCR3L              (*(volatile uint8_t __xdata *)0xfeda)
#define     PWMA_CCR4               (*(volatile uint16_t __xdata *)0xfedb)
#define     PWMA_CCR4H              (*(volatile uint8_t __xdata *)0xfedb)
#define     PWMA_CCR4L              (*(volatile uint8_t __xdata *)0xfedc)
#define     PWMA_BKR                (*(volatile uint8_t __xdata *)0xfedd)
#define     PWMA_DTR                (*(volatile uint8_t __xdata *)0xfede)
#define     PWMA_OISR               (*(volatile uint8_t __xdata *)0xfedf)
#define     PWMB_CR1                (*(volatile uint8_t __xdata *)0xfee0)
#define     PWMB_CR2                (*(volatile uint8_t __xdata *)0xfee1)
#define     PWMB_SMCR               (*(volatile uint8_t __xdata *)0xfee2)
#define     PWMB_ETR                (*(volatile uint8_t __xdata *)0xfee3)
#define     PWMB_IER                (*(volatile uint8_t __xdata *)0xfee4)
#define     PWMB_SR1                (*(volatile uint8_t __xdata *)0xfee5)
#define     PWMB_SR2                (*(volatile uint8_t __xdata *)0xfee6)
#define     PWMB_EGR                (*(volatile uint8_t __xdata *)0xfee7)
#define     PWMB_CCMR1              (*(volatile uint8_t __xdata *)0xfee8)
#define     PWMB_CCMR2              (*(volatile uint8_t __xdata *)0xfee9)
#define     PWMB_CCMR3              (*(volatile uint8_t __xdata *)0xfeea)
#define     PWMB_CCMR4              (*(volatile uint8_t __xdata *)0xfeeb)
#define     PWMB_CCER1              (*(volatile uint8_t __xdata *)0xfeec)
#define     PWMB_CCER2              (*(volatile uint8_t __xdata *)0xfeed)
#define     PWMB_CNTR               (*(volatile uint16_t __xdata *)0xfeee)
#define     PWMB_CNTRH              (*(volatile uint8_t __xdata *)0xfeee)
#define     PWMB_CNTRL              (*(volatile uint8_t __xdata *)0xfeef)
#define     PWMB_PSCR               (*(volatile uint16_t __xdata *)0xfef0)
#define     PWMB_PSCRH              (*(volatile uint8_t __xdata *)0xfef0)
#define     PWMB_PSCRL              (*(volatile uint8_t __xdata *)0xfef1)
#define     PWMB_ARR                (*(volatile uint16_t __xdata *)0xfef2)
#define     PWMB_ARRH               (*(volatile uint8_t __xdata *)0xfef2)
#define     PWMB_ARRL               (*(volatile uint8_t __xdata *)0xfef3)
#define     PWMB_RCR                (*(volatile uint8_t __xdata *)0xfef4)
#define     PWMB_CCR5               (*(volatile uint16_t __xdata *)0xfef5)
#define     PWMB_CCR5H              (*(volatile uint8_t __xdata *)0xfef5)
#define     PWMB_CCR5L              (*(volatile uint8_t __xdata *)0xfef6)
#define     PWMB_CCR6               (*(volatile uint16_t __xdata *)0xfef7)
#define     PWMB_CCR6H              (*(volatile uint8_t __xdata *)0xfef7)
#define     PWMB_CCR6L              (*(volatile uint8_t __xdata *)0xfef8)
#define     PWMB_CCR7               (*(volatile uint16_t __xdata *)0xfef9)
#define     PWMB_CCR7H              (*(volatile uint8_t __xdata *)0xfef9)
#define     PWMB_CCR7L              (*(volatile uint8_t __xdata *)0xfefa)
#define     PWMB_CCR8               (*(volatile uint16_t __xdata *)0xfefb)
#define     PWMB_CCR8H              (*(volatile uint8_t __xdata *)0xfefb)
#define     PWMB_CCR8L              (*(volatile uint8_t __xdata *)0xfefc)
#define     PWMB_BKR                (*(volatile uint8_t __xdata *)0xfefd)
#define     PWMB_DTR                (*(volatile uint8_t __xdata *)0xfefe)
#define     PWMB_OISR               (*(volatile uint8_t __xdata *)0xfeff)

/////////////////////////////////////////////////
//FD00H-FDFFH
/////////////////////////////////////////////////

#define     P0INTE                  (*(volatile uint8_t __xdata *)0xfd00)
#define     P1INTE                  (*(volatile uint8_t __xdata *)0xfd01)
#define     P2INTE                  (*(volatile uint8_t __xdata *)0xfd02)
#define     P3INTE                  (*(volatile uint8_t __xdata *)0xfd03)
#define     P4INTE                  (*(volatile uint8_t __xdata *)0xfd04)
#define     P5INTE                  (*(volatile uint8_t __xdata *)0xfd05)
#define     P6INTE                  (*(volatile uint8_t __xdata *)0xfd06)
#define     P7INTE                  (*(volatile uint8_t __xdata *)0xfd07)
#define     P0INTF                  (*(volatile uint8_t __xdata *)0xfd10)
#define     P1INTF                  (*(volatile uint8_t __xdata *)0xfd11)
#define     P2INTF                  (*(volatile uint8_t __xdata *)0xfd12)
#define     P3INTF                  (*(volatile uint8_t __xdata *)0xfd13)
#define     P4INTF                  (*(volatile uint8_t __xdata *)0xfd14)
#define     P5INTF                  (*(volatile uint8_t __xdata *)0xfd15)
#define     P6INTF                  (*(volatile uint8_t __xdata *)0xfd16)
#define     P7INTF                  (*(volatile uint8_t __xdata *)0xfd17)
#define     P0IM0                   (*(volatile uint8_t __xdata *)0xfd20)
#define     P1IM0                   (*(volatile uint8_t __xdata *)0xfd21)
#define     P2IM0                   (*(volatile uint8_t __xdata *)0xfd22)
#define     P3IM0                   (*(volatile uint8_t __xdata *)0xfd23)
#define     P4IM0                   (*(volatile uint8_t __xdata *)0xfd24)
#define     P5IM0                   (*(volatile uint8_t __xdata *)0xfd25)
#define     P6IM0                   (*(volatile uint8_t __xdata *)0xfd26)
#define     P7IM0                   (*(volatile uint8_t __xdata *)0xfd27)
#define     P0IM1                   (*(volatile uint8_t __xdata *)0xfd30)
#define     P1IM1                   (*(volatile uint8_t __xdata *)0xfd31)
#define     P2IM1                   (*(volatile uint8_t __xdata *)0xfd32)
#define     P3IM1                   (*(volatile uint8_t __xdata *)0xfd33)
#define     P4IM1                   (*(volatile uint8_t __xdata *)0xfd34)
#define     P5IM1                   (*(volatile uint8_t __xdata *)0xfd35)
#define     P6IM1                   (*(volatile uint8_t __xdata *)0xfd36)
#define     P7IM1                   (*(volatile uint8_t __xdata *)0xfd37)
#define     P0WKUE                  (*(volatile uint8_t __xdata *)0xfd40)
#define     P1WKUE                  (*(volatile uint8_t __xdata *)0xfd41)
#define     P2WKUE                  (*(volatile uint8_t __xdata *)0xfd42)
#define     P3WKUE                  (*(volatile uint8_t __xdata *)0xfd43)
#define     P4WKUE                  (*(volatile uint8_t __xdata *)0xfd44)
#define     P5WKUE                  (*(volatile uint8_t __xdata *)0xfd45)
#define     P6WKUE                  (*(volatile uint8_t __xdata *)0xfd46)
#define     P7WKUE                  (*(volatile uint8_t __xdata *)0xfd47)

#define     PINIPL                  (*(volatile uint8_t __xdata *)0xfd60)
#define     PINIPH                  (*(volatile uint8_t __xdata *)0xfd61)
#define     P_SWX1                  (*(volatile uint8_t __xdata *)0xfd69)

#define     CRECR                   (*(volatile uint8_t __xdata *)0xfda8)
#define     CRECNTH                 (*(volatile uint8_t __xdata *)0xfda9)
#define     CRECNTL                 (*(volatile uint8_t __xdata *)0xfdaa)
#define     CRERES                  (*(volatile uint8_t __xdata *)0xfdab)

#define     CHIPID                  ( (volatile uint8_t __xdata *)0xfde0)

#define     CHIPID0                 (*(volatile uint8_t __xdata *)0xfde0)
#define     CHIPID1                 (*(volatile uint8_t __xdata *)0xfde1)
#define     CHIPID2                 (*(volatile uint8_t __xdata *)0xfde2)
#define     CHIPID3                 (*(volatile uint8_t __xdata *)0xfde3)
#define     CHIPID4                 (*(volatile uint8_t __xdata *)0xfde4)
#define     CHIPID5                 (*(volatile uint8_t __xdata *)0xfde5)
#define     CHIPID6                 (*(volatile uint8_t __xdata *)0xfde6)
#define     CHIPID7                 (*(volatile uint8_t __xdata *)0xfde7)
#define     CHIPID8                 (*(volatile uint8_t __xdata *)0xfde8)
#define     CHIPID9                 (*(volatile uint8_t __xdata *)0xfde9)
#define     CHIPID10                (*(volatile uint8_t __xdata *)0xfdea)
#define     CHIPID11                (*(volatile uint8_t __xdata *)0xfdeb)
#define     CHIPID12                (*(volatile uint8_t __xdata *)0xfdec)
#define     CHIPID13                (*(volatile uint8_t __xdata *)0xfded)
#define     CHIPID14                (*(volatile uint8_t __xdata *)0xfdee)
#define     CHIPID15                (*(volatile uint8_t __xdata *)0xfdef)
#define     CHIPID16                (*(volatile uint8_t __xdata *)0xfdf0)
#define     CHIPID17                (*(volatile uint8_t __xdata *)0xfdf1)
#define     CHIPID18                (*(volatile uint8_t __xdata *)0xfdf2)
#define     CHIPID19                (*(volatile uint8_t __xdata *)0xfdf3)
#define     CHIPID20                (*(volatile uint8_t __xdata *)0xfdf4)
#define     CHIPID21                (*(volatile uint8_t __xdata *)0xfdf5)
#define     CHIPID22                (*(volatile uint8_t __xdata *)0xfdf6)
#define     CHIPID23                (*(volatile uint8_t __xdata *)0xfdf7)
#define     CHIPID24                (*(volatile uint8_t __xdata *)0xfdf8)
#define     CHIPID25                (*(volatile uint8_t __xdata *)0xfdf9)
#define     CHIPID26                (*(volatile uint8_t __xdata *)0xfdfa)
#define     CHIPID27                (*(volatile uint8_t __xdata *)0xfdfb)
#define     CHIPID28                (*(volatile uint8_t __xdata *)0xfdfc)
#define     CHIPID29                (*(volatile uint8_t __xdata *)0xfdfd)
#define     CHIPID30                (*(volatile uint8_t __xdata *)0xfdfe)
#define     CHIPID31                (*(volatile uint8_t __xdata *)0xfdff)

/////////////////////////////////////////////////
//FC00H-FCFFH
/////////////////////////////////////////////////

#define     MD3                     (*(volatile uint8_t __xdata *)0xfcf0)
#define     MD2                     (*(volatile uint8_t __xdata *)0xfcf1)
#define     MD1                     (*(volatile uint8_t __xdata *)0xfcf2)
#define     MD0                     (*(volatile uint8_t __xdata *)0xfcf3)
#define     MD5                     (*(volatile uint8_t __xdata *)0xfcf4)
#define     MD4                     (*(volatile uint8_t __xdata *)0xfcf5)
#define     ARCON                   (*(volatile uint8_t __xdata *)0xfcf6)
#define     OPCON                   (*(volatile uint8_t __xdata *)0xfcf7)

/////////////////////////////////////////////////
//FB00H-FBFFH
/////////////////////////////////////////////////

#define     COMEN                   (*(volatile uint8_t __xdata *)0xfb00)
#define     SEGENL                  (*(volatile uint8_t __xdata *)0xfb01)
#define     SEGENH                  (*(volatile uint8_t __xdata *)0xfb02)
#define     LEDCTRL                 (*(volatile uint8_t __xdata *)0xfb03)
#define     LEDCKS                  (*(volatile uint8_t __xdata *)0xfb04)
#define     COM0_DA_L               (*(volatile uint8_t __xdata *)0xfb10)
#define     COM1_DA_L               (*(volatile uint8_t __xdata *)0xfb11)
#define     COM2_DA_L               (*(volatile uint8_t __xdata *)0xfb12)
#define     COM3_DA_L               (*(volatile uint8_t __xdata *)0xfb13)
#define     COM4_DA_L               (*(volatile uint8_t __xdata *)0xfb14)
#define     COM5_DA_L               (*(volatile uint8_t __xdata *)0xfb15)
#define     COM6_DA_L               (*(volatile uint8_t __xdata *)0xfb16)
#define     COM7_DA_L               (*(volatile uint8_t __xdata *)0xfb17)
#define     COM0_DA_H               (*(volatile uint8_t __xdata *)0xfb18)
#define     COM1_DA_H               (*(volatile uint8_t __xdata *)0xfb19)
#define     COM2_DA_H               (*(volatile uint8_t __xdata *)0xfb1a)
#define     COM3_DA_H               (*(volatile uint8_t __xdata *)0xfb1b)
#define     COM4_DA_H               (*(volatile uint8_t __xdata *)0xfb1c)
#define     COM5_DA_H               (*(volatile uint8_t __xdata *)0xfb1d)
#define     COM6_DA_H               (*(volatile uint8_t __xdata *)0xfb1e)
#define     COM7_DA_H               (*(volatile uint8_t __xdata *)0xfb1f)
#define     COM0_DC_L               (*(volatile uint8_t __xdata *)0xfb20)
#define     COM1_DC_L               (*(volatile uint8_t __xdata *)0xfb21)
#define     COM2_DC_L               (*(volatile uint8_t __xdata *)0xfb22)
#define     COM3_DC_L               (*(volatile uint8_t __xdata *)0xfb23)
#define     COM4_DC_L               (*(volatile uint8_t __xdata *)0xfb24)
#define     COM5_DC_L               (*(volatile uint8_t __xdata *)0xfb25)
#define     COM6_DC_L               (*(volatile uint8_t __xdata *)0xfb26)
#define     COM7_DC_L               (*(volatile uint8_t __xdata *)0xfb27)
#define     COM0_DC_H               (*(volatile uint8_t __xdata *)0xfb28)
#define     COM1_DC_H               (*(volatile uint8_t __xdata *)0xfb29)
#define     COM2_DC_H               (*(volatile uint8_t __xdata *)0xfb2a)
#define     COM3_DC_H               (*(volatile uint8_t __xdata *)0xfb2b)
#define     COM4_DC_H               (*(volatile uint8_t __xdata *)0xfb2c)
#define     COM5_DC_H               (*(volatile uint8_t __xdata *)0xfb2d)
#define     COM6_DC_H               (*(volatile uint8_t __xdata *)0xfb2e)
#define     COM7_DC_H               (*(volatile uint8_t __xdata *)0xfb2f)

#define     CRC16_CR                (*(volatile uint8_t __xdata *)0xfb30)
#define     CRC16_DIN               (*(volatile uint8_t __xdata *)0xfb31)
#define     CRC16_DOH               (*(volatile uint8_t __xdata *)0xfb32)
#define     CRC16_DOL               (*(volatile uint8_t __xdata *)0xfb33)

#define     TSCHEN1                 (*(volatile uint8_t __xdata *)0xfb40)
#define     TSCHEN2                 (*(volatile uint8_t __xdata *)0xfb41)
#define     TSCFG1                  (*(volatile uint8_t __xdata *)0xfb42)
#define     TSCFG2                  (*(volatile uint8_t __xdata *)0xfb43)
#define     TSWUTC                  (*(volatile uint8_t __xdata *)0xfb44)
#define     TSCTRL                  (*(volatile uint8_t __xdata *)0xfb45)
#define     TSSTA1                  (*(volatile uint8_t __xdata *)0xfb46)
#define     TSSTA2                  (*(volatile uint8_t __xdata *)0xfb47)
#define     TSRT                    (*(volatile uint8_t __xdata *)0xfb48)
#define     TSDAT                   (*(volatile uint16_t __xdata *)0xfb49)
#define     TSDATH                  (*(volatile uint8_t __xdata *)0xfb49)
#define     TSDATL                  (*(volatile uint8_t __xdata *)0xfb4A)
#define     TSTH00                  (*(volatile uint16_t __xdata *)0xfb50)
#define     TSTH00H                 (*(volatile uint8_t __xdata *)0xfb50)
#define     TSTH00L                 (*(volatile uint8_t __xdata *)0xfb51)
#define     TSTH01                  (*(volatile uint16_t __xdata *)0xfb52)
#define     TSTH01H                 (*(volatile uint8_t __xdata *)0xfb52)
#define     TSTH01L                 (*(volatile uint8_t __xdata *)0xfb53)
#define     TSTH02                  (*(volatile uint16_t __xdata *)0xfb54)
#define     TSTH02H                 (*(volatile uint8_t __xdata *)0xfb54)
#define     TSTH02L                 (*(volatile uint8_t __xdata *)0xfb55)
#define     TSTH03                  (*(volatile uint16_t __xdata *)0xfb56)
#define     TSTH03H                 (*(volatile uint8_t __xdata *)0xfb56)
#define     TSTH03L                 (*(volatile uint8_t __xdata *)0xfb57)
#define     TSTH04                  (*(volatile uint16_t __xdata *)0xfb58)
#define     TSTH04H                 (*(volatile uint8_t __xdata *)0xfb58)
#define     TSTH04L                 (*(volatile uint8_t __xdata *)0xfb59)
#define     TSTH05                  (*(volatile uint16_t __xdata *)0xfb5a)
#define     TSTH05H                 (*(volatile uint8_t __xdata *)0xfb5a)
#define     TSTH05L                 (*(volatile uint8_t __xdata *)0xfb5b)
#define     TSTH06                  (*(volatile uint16_t __xdata *)0xfb5c)
#define     TSTH06H                 (*(volatile uint8_t __xdata *)0xfb5c)
#define     TSTH06L                 (*(volatile uint8_t __xdata *)0xfb5d)
#define     TSTH07                  (*(volatile uint16_t __xdata *)0xfb5e)
#define     TSTH07H                 (*(volatile uint8_t __xdata *)0xfb5e)
#define     TSTH07L                 (*(volatile uint8_t __xdata *)0xfb5f)
#define     TSTH08                  (*(volatile uint16_t __xdata *)0xfb60)
#define     TSTH08H                 (*(volatile uint8_t __xdata *)0xfb60)
#define     TSTH08L                 (*(volatile uint8_t __xdata *)0xfb61)
#define     TSTH09                  (*(volatile uint16_t __xdata *)0xfb62)
#define     TSTH09H                 (*(volatile uint8_t __xdata *)0xfb62)
#define     TSTH09L                 (*(volatile uint8_t __xdata *)0xfb63)
#define     TSTH10                  (*(volatile uint16_t __xdata *)0xfb64)
#define     TSTH10H                 (*(volatile uint8_t __xdata *)0xfb64)
#define     TSTH10L                 (*(volatile uint8_t __xdata *)0xfb65)
#define     TSTH11                  (*(volatile uint16_t __xdata *)0xfb66)
#define     TSTH11H                 (*(volatile uint8_t __xdata *)0xfb66)
#define     TSTH11L                 (*(volatile uint8_t __xdata *)0xfb67)
#define     TSTH12                  (*(volatile uint16_t __xdata *)0xfb68)
#define     TSTH12H                 (*(volatile uint8_t __xdata *)0xfb68)
#define     TSTH12L                 (*(volatile uint8_t __xdata *)0xfb69)
#define     TSTH13                  (*(volatile uint16_t __xdata *)0xfb6a)
#define     TSTH13H                 (*(volatile uint8_t __xdata *)0xfb6a)
#define     TSTH13L                 (*(volatile uint8_t __xdata *)0xfb6b)
#define     TSTH14                  (*(volatile uint16_t __xdata *)0xfb6c)
#define     TSTH14H                 (*(volatile uint8_t __xdata *)0xfb6c)
#define     TSTH14L                 (*(volatile uint8_t __xdata *)0xfb6d)
#define     TSTH15                  (*(volatile uint16_t __xdata *)0xfb6e)
#define     TSTH15H                 (*(volatile uint8_t __xdata *)0xfb6e)
#define     TSTH15L                 (*(volatile uint8_t __xdata *)0xfb6f)

#define     LCDCFG                  (*(volatile uint8_t __xdata *)0xfb80)
#define     LCDCFG2                 (*(volatile uint8_t __xdata *)0xfb81)
#define     DBLEN                   (*(volatile uint8_t __xdata *)0xfb82)
#define     COMLENL                 (*(volatile uint8_t __xdata *)0xfb83)
#define     COMLENM                 (*(volatile uint8_t __xdata *)0xfb84)
#define     COMLENH                 (*(volatile uint8_t __xdata *)0xfb85)
#define     BLINKRATE               (*(volatile uint8_t __xdata *)0xfb86)
#define     LCDCR                   (*(volatile uint8_t __xdata *)0xfb87)
#define     COMON                   (*(volatile uint8_t __xdata *)0xfb88)
#define     SEGON1                  (*(volatile uint8_t __xdata *)0xfb8a)
#define     SEGON2                  (*(volatile uint8_t __xdata *)0xfb8b)
#define     SEGON3                  (*(volatile uint8_t __xdata *)0xfb8c)
#define     SEGON4                  (*(volatile uint8_t __xdata *)0xfb8d)
#define     SEGON5                  (*(volatile uint8_t __xdata *)0xfb8e)
#define     C0SEGV0                 (*(volatile uint8_t __xdata *)0xfb90)
#define     C0SEGV1                 (*(volatile uint8_t __xdata *)0xfb91)
#define     C0SEGV2                 (*(volatile uint8_t __xdata *)0xfb92)
#define     C0SEGV3                 (*(volatile uint8_t __xdata *)0xfb93)
#define     C0SEGV4                 (*(volatile uint8_t __xdata *)0xfb94)
#define     C1SEGV0                 (*(volatile uint8_t __xdata *)0xfb98)
#define     C1SEGV1                 (*(volatile uint8_t __xdata *)0xfb99)
#define     C1SEGV2                 (*(volatile uint8_t __xdata *)0xfb9a)
#define     C1SEGV3                 (*(volatile uint8_t __xdata *)0xfb9b)
#define     C1SEGV4                 (*(volatile uint8_t __xdata *)0xfb9c)
#define     C2SEGV0                 (*(volatile uint8_t __xdata *)0xfba0)
#define     C2SEGV1                 (*(volatile uint8_t __xdata *)0xfba1)
#define     C2SEGV2                 (*(volatile uint8_t __xdata *)0xfba2)
#define     C2SEGV3                 (*(volatile uint8_t __xdata *)0xfba3)
#define     C2SEGV4                 (*(volatile uint8_t __xdata *)0xfba4)
#define     C3SEGV0                 (*(volatile uint8_t __xdata *)0xfba8)
#define     C3SEGV1                 (*(volatile uint8_t __xdata *)0xfba9)
#define     C3SEGV2                 (*(volatile uint8_t __xdata *)0xfbaa)
#define     C3SEGV3                 (*(volatile uint8_t __xdata *)0xfbab)
#define     C3SEGV4                 (*(volatile uint8_t __xdata *)0xfbac)

#define     HSPWMA_CFG              (*(volatile uint8_t __xdata *)0xfbf0)
#define     HSPWMA_ADR              (*(volatile uint8_t __xdata *)0xfbf1)
#define     HSPWMA_DAT              (*(volatile uint8_t __xdata *)0xfbf2)

#define     HSPWMB_CFG              (*(volatile uint8_t __xdata *)0xfbf4)
#define     HSPWMB_ADR              (*(volatile uint8_t __xdata *)0xfbf5)
#define     HSPWMB_DAT              (*(volatile uint8_t __xdata *)0xfbf6)

/////////////////////////////////////////////////
//FA00H-FAFFH
/////////////////////////////////////////////////

#define     DMA_M2M_CFG             (*(volatile uint8_t __xdata *)0xfa00)
#define     DMA_M2M_CR              (*(volatile uint8_t __xdata *)0xfa01)
#define     DMA_M2M_STA             (*(volatile uint8_t __xdata *)0xfa02)
#define     DMA_M2M_AMT             (*(volatile uint8_t __xdata *)0xfa03)
#define     DMA_M2M_DONE            (*(volatile uint8_t __xdata *)0xfa04)
#define     DMA_M2M_TXAH            (*(volatile uint8_t __xdata *)0xfa05)
#define     DMA_M2M_TXAL            (*(volatile uint8_t __xdata *)0xfa06)
#define     DMA_M2M_RXAH            (*(volatile uint8_t __xdata *)0xfa07)
#define     DMA_M2M_RXAL            (*(volatile uint8_t __xdata *)0xfa08)

#define     DMA_ADC_CFG             (*(volatile uint8_t __xdata *)0xfa10)
#define     DMA_ADC_CR              (*(volatile uint8_t __xdata *)0xfa11)
#define     DMA_ADC_STA             (*(volatile uint8_t __xdata *)0xfa12)
#define     DMA_ADC_RXA             (*(volatile uint16_t __xdata *)0xfa17)
#define     DMA_ADC_RXAH            (*(volatile uint8_t __xdata *)0xfa17)
#define     DMA_ADC_RXAL            (*(volatile uint8_t __xdata *)0xfa18)
#define     DMA_ADC_CFG2            (*(volatile uint8_t __xdata *)0xfa19)
#define     DMA_ADC_CHSW0           (*(volatile uint8_t __xdata *)0xfa1a)
#define     DMA_ADC_CHSW1           (*(volatile uint8_t __xdata *)0xfa1b)

#define     DMA_SPI_CFG             (*(volatile uint8_t __xdata *)0xfa20)
#define     DMA_SPI_CR              (*(volatile uint8_t __xdata *)0xfa21)
#define     DMA_SPI_STA             (*(volatile uint8_t __xdata *)0xfa22)
#define     DMA_SPI_AMT             (*(volatile uint8_t __xdata *)0xfa23)
#define     DMA_SPI_DONE            (*(volatile uint8_t __xdata *)0xfa24)
#define     DMA_SPI_TXA             (*(volatile uint16_t __xdata *)0xfa25)
#define     DMA_SPI_TXAH            (*(volatile uint8_t __xdata *)0xfa25)
#define     DMA_SPI_TXAL            (*(volatile uint8_t __xdata *)0xfa26)
#define     DMA_SPI_RXA             (*(volatile uint16_t __xdata *)0xfa27)
#define     DMA_SPI_RXAH            (*(volatile uint8_t __xdata *)0xfa27)
#define     DMA_SPI_RXAL            (*(volatile uint8_t __xdata *)0xfa28)
#define     DMA_SPI_CFG2            (*(volatile uint8_t __xdata *)0xfa29)

#define     DMA_UR1T_CFG            (*(volatile uint8_t __xdata *)0xfa30)
#define     DMA_UR1T_CR             (*(volatile uint8_t __xdata *)0xfa31)
#define     DMA_UR1T_STA            (*(volatile uint8_t __xdata *)0xfa32)
#define     DMA_UR1T_AMT            (*(volatile uint8_t __xdata *)0xfa33)
#define     DMA_UR1T_DONE           (*(volatile uint8_t __xdata *)0xfa34)
#define     DMA_UR1T_TXA            (*(volatile uint16_t __xdata *)0xfa35)
#define     DMA_UR1T_TXAH           (*(volatile uint8_t __xdata *)0xfa35)
#define     DMA_UR1T_TXAL           (*(volatile uint8_t __xdata *)0xfa36)
#define     DMA_UR1R_CFG            (*(volatile uint8_t __xdata *)0xfa38)
#define     DMA_UR1R_CR             (*(volatile uint8_t __xdata *)0xfa39)
#define     DMA_UR1R_STA            (*(volatile uint8_t __xdata *)0xfa3a)
#define     DMA_UR1R_AMT            (*(volatile uint8_t __xdata *)0xfa3b)
#define     DMA_UR1R_DONE           (*(volatile uint8_t __xdata *)0xfa3c)
#define     DMA_UR1R_RXA            (*(volatile uint16_t __xdata *)0xfa3d)
#define     DMA_UR1R_RXAH           (*(volatile uint8_t __xdata *)0xfa3d)
#define     DMA_UR1R_RXAL           (*(volatile uint8_t __xdata *)0xfa3e)

#define     DMA_UR2T_CFG            (*(volatile uint8_t __xdata *)0xfa40)
#define     DMA_UR2T_CR             (*(volatile uint8_t __xdata *)0xfa41)
#define     DMA_UR2T_STA            (*(volatile uint8_t __xdata *)0xfa42)
#define     DMA_UR2T_AMT            (*(volatile uint8_t __xdata *)0xfa43)
#define     DMA_UR2T_DONE           (*(volatile uint8_t __xdata *)0xfa44)
#define     DMA_UR2T_TXA            (*(volatile uint16_t __xdata *)0xfa45)
#define     DMA_UR2T_TXAH           (*(volatile uint8_t __xdata *)0xfa45)
#define     DMA_UR2T_TXAL           (*(volatile uint8_t __xdata *)0xfa46)
#define     DMA_UR2R_CFG            (*(volatile uint8_t __xdata *)0xfa48)
#define     DMA_UR2R_CR             (*(volatile uint8_t __xdata *)0xfa49)
#define     DMA_UR2R_STA            (*(volatile uint8_t __xdata *)0xfa4a)
#define     DMA_UR2R_AMT            (*(volatile uint8_t __xdata *)0xfa4b)
#define     DMA_UR2R_DONE           (*(volatile uint8_t __xdata *)0xfa4c)
#define     DMA_UR2R_RXA            (*(volatile uint16_t __xdata *)0xfa4d)
#define     DMA_UR2R_RXAH           (*(volatile uint8_t __xdata *)0xfa4d)
#define     DMA_UR2R_RXAL           (*(volatile uint8_t __xdata *)0xfa4e)

#define     DMA_UR3T_CFG            (*(volatile uint8_t __xdata *)0xfa50)
#define     DMA_UR3T_CR             (*(volatile uint8_t __xdata *)0xfa51)
#define     DMA_UR3T_STA            (*(volatile uint8_t __xdata *)0xfa52)
#define     DMA_UR3T_AMT            (*(volatile uint8_t __xdata *)0xfa53)
#define     DMA_UR3T_DONE           (*(volatile uint8_t __xdata *)0xfa54)
#define     DMA_UR3T_TXA            (*(volatile uint16_t __xdata *)0xfa55)
#define     DMA_UR3T_TXAH           (*(volatile uint8_t __xdata *)0xfa55)
#define     DMA_UR3T_TXAL           (*(volatile uint8_t __xdata *)0xfa56)
#define     DMA_UR3R_CFG            (*(volatile uint8_t __xdata *)0xfa58)
#define     DMA_UR3R_CR             (*(volatile uint8_t __xdata *)0xfa59)
#define     DMA_UR3R_STA            (*(volatile uint8_t __xdata *)0xfa5a)
#define     DMA_UR3R_AMT            (*(volatile uint8_t __xdata *)0xfa5b)
#define     DMA_UR3R_DONE           (*(volatile uint8_t __xdata *)0xfa5c)
#define     DMA_UR3R_RXA            (*(volatile uint16_t __xdata *)0xfa5d)
#define     DMA_UR3R_RXAH           (*(volatile uint8_t __xdata *)0xfa5d)
#define     DMA_UR3R_RXAL           (*(volatile uint8_t __xdata *)0xfa5e)

#define     DMA_UR4T_CFG            (*(volatile uint8_t __xdata *)0xfa60)
#define     DMA_UR4T_CR             (*(volatile uint8_t __xdata *)0xfa61)
#define     DMA_UR4T_STA            (*(volatile uint8_t __xdata *)0xfa62)
#define     DMA_UR4T_AMT            (*(volatile uint8_t __xdata *)0xfa63)
#define     DMA_UR4T_DONE           (*(volatile uint8_t __xdata *)0xfa64)
#define     DMA_UR4T_TXA            (*(volatile uint16_t __xdata *)0xfa65)
#define     DMA_UR4T_TXAH           (*(volatile uint8_t __xdata *)0xfa65)
#define     DMA_UR4T_TXAL           (*(volatile uint8_t __xdata *)0xfa66)
#define     DMA_UR4R_CFG            (*(volatile uint8_t __xdata *)0xfa68)
#define     DMA_UR4R_CR             (*(volatile uint8_t __xdata *)0xfa69)
#define     DMA_UR4R_STA            (*(volatile uint8_t __xdata *)0xfa6a)
#define     DMA_UR4R_AMT            (*(volatile uint8_t __xdata *)0xfa6b)
#define     DMA_UR4R_DONE           (*(volatile uint8_t __xdata *)0xfa6c)
#define     DMA_UR4R_RXA            (*(volatile uint16_t __xdata *)0xfa6d)
#define     DMA_UR4R_RXAH           (*(volatile uint8_t __xdata *)0xfa6d)
#define     DMA_UR4R_RXAL           (*(volatile uint8_t __xdata *)0xfa6e)

#define     DMA_LCM_CFG             (*(volatile uint8_t __xdata *)0xfa70)
#define     DMA_LCM_CR              (*(volatile uint8_t __xdata *)0xfa71)
#define     DMA_LCM_STA             (*(volatile uint8_t __xdata *)0xfa72)
#define     DMA_LCM_AMT             (*(volatile uint8_t __xdata *)0xfa73)
#define     DMA_LCM_DONE            (*(volatile uint8_t __xdata *)0xfa74)
#define     DMA_LCM_TXA             (*(volatile uint16_t __xdata *)0xfa75)
#define     DMA_LCM_TXAH            (*(volatile uint8_t __xdata *)0xfa75)
#define     DMA_LCM_TXAL            (*(volatile uint8_t __xdata *)0xfa76)
#define     DMA_LCM_RXA             (*(volatile uint16_t __xdata *)0xfa77)
#define     DMA_LCM_RXAH            (*(volatile uint8_t __xdata *)0xfa77)
#define     DMA_LCM_RXAL            (*(volatile uint8_t __xdata *)0xfa78)

/////////////////////////////////////////////////
//F900H-F9FFH
/////////////////////////////////////////////////

#define     PWMA_ENO2               (*(volatile uint8_t __xdata *)0xf930)
#define     PWMA_IOAUX2             (*(volatile uint8_t __xdata *)0xf931)
#define     PWMA_CR3                (*(volatile uint8_t __xdata *)0xf932)
#define     PWMA_SR3                (*(volatile uint8_t __xdata *)0xf933)
#define     PWMA_CCER3              (*(volatile uint8_t __xdata *)0xf934)
#define     PWMA_CCMR1X             (*(volatile uint8_t __xdata *)0xf938)
#define     PWMA_CCMR2X             (*(volatile uint8_t __xdata *)0xf939)
#define     PWMA_CCMR3X             (*(volatile uint8_t __xdata *)0xf93a)
#define     PWMA_CCMR4X             (*(volatile uint8_t __xdata *)0xf93b)
#define     PWMA_CCMR5              (*(volatile uint8_t __xdata *)0xf93c)
#define     PWMA_CCMR5X             (*(volatile uint8_t __xdata *)0xf93d)
#define     PWMA_CCMR6              (*(volatile uint8_t __xdata *)0xf93e)
#define     PWMA_CCMR6X             (*(volatile uint8_t __xdata *)0xf93f)
#define     PWMA_CCR5H              (*(volatile uint8_t __xdata *)0xf940)
#define     PWMA_CCR5L              (*(volatile uint8_t __xdata *)0xf941)
#define     PWMA_CCR5X              (*(volatile uint8_t __xdata *)0xf942)
#define     PWMA_CCR6H              (*(volatile uint8_t __xdata *)0xf943)
#define     PWMA_CCR6L              (*(volatile uint8_t __xdata *)0xf944)

/////////////////////////////////////////////////
//USB Control Regiter
/////////////////////////////////////////////////

//sfr       USBCLK      =           0xdc;
//sfr       USBDAT      =           0xec;
//sfr       USBCON      =           0xf4;
//sfr       USBADR      =           0xfc;

//使用方法:
//      char dat;
//
//      READ_USB(CSR0, dat);        //读USB寄存器
//      WRITE_USB(FADDR, 0x00);     //写USB寄存器

#define     READ_USB(reg, dat)          \
            {                           \
                while (USBADR & 0x80);  \
                USBADR = (reg) | 0x80;  \
                while (USBADR & 0x80);  \
                (dat) = USBDAT;         \
            }

#define     WRITE_USB(reg, dat)         \
            {                           \
                while (USBADR & 0x80);  \
                USBADR = (reg) & 0x7f;  \
                USBDAT = (dat);         \
            }

#define     USBBASE                 0
#define     FADDR                   (USBBASE + 0)
#define     UPDATE                  0x80
#define     POWER                   (USBBASE + 1)
#define     ISOUD                   0x80
#define     USBRST                  0x08
#define     USBRSU                  0x04
#define     USBSUS                  0x02
#define     ENSUS                   0x01
#define     INTRIN1                 (USBBASE + 2)
#define     EP5INIF                 0x20
#define     EP4INIF                 0x10
#define     EP3INIF                 0x08
#define     EP2INIF                 0x04
#define     EP1INIF                 0x02
#define     EP0IF                   0x01
#define     INTROUT1                (USBBASE + 4)
#define     EP5OUTIF                0x20
#define     EP4OUTIF                0x10
#define     EP3OUTIF                0x08
#define     EP2OUTIF                0x04
#define     EP1OUTIF                0x02
#define     INTRUSB                 (USBBASE + 6)
#define     SOFIF                   0x08
#define     RSTIF                   0x04
#define     RSUIF                   0x02
#define     SUSIF                   0x01
#define     INTRIN1E                (USBBASE + 7)
#define     EP5INIE                 0x20
#define     EP4INIE                 0x10
#define     EP3INIE                 0x08
#define     EP2INIE                 0x04
#define     EP1INIE                 0x02
#define     EP0IE                   0x01
#define     INTROUT1E               (USBBASE + 9)
#define     EP5OUTIE                0x20
#define     EP4OUTIE                0x10
#define     EP3OUTIE                0x08
#define     EP2OUTIE                0x04
#define     EP1OUTIE                0x02
#define     INTRUSBE                (USBBASE + 11)
#define     SOFIE                   0x08
#define     RSTIE                   0x04
#define     RSUIE                   0x02
#define     SUSIE                   0x01
#define     FRAME1                  (USBBASE + 12)
#define     FRAME2                  (USBBASE + 13)
#define     INDEX                   (USBBASE + 14)
#define     INMAXP                  (USBBASE + 16)
#define     CSR0                    (USBBASE + 17)
#define     SSUEND                  0x80
#define     SOPRDY                  0x40
#define     SDSTL                   0x20
#define     SUEND                   0x10
#define     DATEND                  0x08
#define     STSTL                   0x04
#define     IPRDY                   0x02
#define     OPRDY                   0x01
#define     INCSR1                  (USBBASE + 17)
#define     INCLRDT                 0x40
#define     INSTSTL                 0x20
#define     INSDSTL                 0x10
#define     INFLUSH                 0x08
#define     INUNDRUN                0x04
#define     INFIFONE                0x02
#define     INIPRDY                 0x01
#define     INCSR2                  (USBBASE + 18)
#define     INAUTOSET               0x80
#define     INISO                   0x40
#define     INMODEIN                0x20
#define     INMODEOUT               0x00
#define     INENDMA                 0x10
#define     INFCDT                  0x08
#define     OUTMAXP                 (USBBASE + 19)
#define     OUTCSR1                 (USBBASE + 20)
#define     OUTCLRDT                0x80
#define     OUTSTSTL                0x40
#define     OUTSDSTL                0x20
#define     OUTFLUSH                0x10
#define     OUTDATERR               0x08
#define     OUTOVRRUN               0x04
#define     OUTFIFOFUL              0x02
#define     OUTOPRDY                0x01
#define     OUTCSR2                 (USBBASE + 21)
#define     OUTAUTOCLR              0x80
#define     OUTISO                  0x40
#define     OUTENDMA                0x20
#define     OUTDMAMD                0x10
#define     COUNT0                  (USBBASE + 22)
#define     OUTCOUNT1               (USBBASE + 22)
#define     OUTCOUNT2               (USBBASE + 23)
#define     FIFO0                   (USBBASE + 32)
#define     FIFO1                   (USBBASE + 33)
#define     FIFO2                   (USBBASE + 34)
#define     FIFO3                   (USBBASE + 35)
#define     FIFO4                   (USBBASE + 36)
#define     FIFO5                   (USBBASE + 37)
#define     UTRKCTL                 (USBBASE + 48)
#define     UTRKSTS                 (USBBASE + 49)

/////////////////////////////////////////////////
//Interrupt Vector
/////////////////////////////////////////////////

#define     INT0_VECTOR             0       //0003H
#define     TMR0_VECTOR             1       //000BH
#define     INT1_VECTOR             2       //0013H
#define     TMR1_VECTOR             3       //001BH
#define     UART1_VECTOR            4       //0023H
#define     ADC_VECTOR              5       //002BH
#define     LVD_VECTOR              6       //0033H
#define     UART2_VECTOR            8       //0043H
#define     SPI_VECTOR              9       //004BH
#define     INT2_VECTOR             10      //0053H
#define     INT3_VECTOR             11      //005BH
#define     TMR2_VECTOR             12      //0063H
#define     USER_VECTOR             13      //006BH
#define     INT4_VECTOR             16      //0083H
#define     UART3_VECTOR            17      //008BH
#define     UART4_VECTOR            18      //0093H
#define     TMR3_VECTOR             19      //009BH
#define     TMR4_VECTOR             20      //00A3H
#define     CMP_VECTOR              21      //00ABH
#define     I2C_VECTOR              24      //00C3H
#define     USB_VECTOR              25      //00CBH
#define     PWMA_VECTOR             26      //00D3H
#define     PWMB_VECTOR             27      //00DBH

#define     TKSU_VECTOR             35      //011BH
#define     RTC_VECTOR              36      //0123H
#define     P0INT_VECTOR            37      //012BH
#define     P1INT_VECTOR            38      //0133H
#define     P2INT_VECTOR            39      //013BH
#define     P3INT_VECTOR            40      //0143H
#define     P4INT_VECTOR            41      //014BH
#define     P5INT_VECTOR            42      //0153H
#define     P6INT_VECTOR            43      //015BH
#define     P7INT_VECTOR            44      //0163H
#define     DMA_M2M_VECTOR          47      //017BH
#define     DMA_ADC_VECTOR          48      //0183H
#define     DMA_SPI_VECTOR          49      //018BH
#define     DMA_UR1T_VECTOR         50      //0193H
#define     DMA_UR1R_VECTOR         51      //019BH
#define     DMA_UR2T_VECTOR         52      //01A3H
#define     DMA_UR2R_VECTOR         53      //01ABH
#define     DMA_UR3T_VECTOR         54      //01B3H
#define     DMA_UR3R_VECTOR         55      //01BBH
#define     DMA_UR4T_VECTOR         56      //01C3H
#define     DMA_UR4R_VECTOR         57      //01CBH
#define     DMA_LCM_VECTOR          58      //01D3H
#define     LCM_VECTOR              59      //01DBH

/////////////////////////////////////////////////

#define	EAXSFR()		P_SW2 |= 0x80		/* MOVX A,@DPTR/MOVX @DPTR,A指令的操作对象为扩展SFR(XSFR) */
#define	EAXRAM()		P_SW2 &= ~0x80		/* MOVX A,@DPTR/MOVX @DPTR,A指令的操作对象为扩展RAM(XRAM) */

/////////////////////////////////////////////////
/*--------------------------------------------------------------------------
 * NOP 延时宏表
 *
 * NOP(n) 展开为 n 条空操作指令，用 SDCC 内联汇编实现。
 * 用 do {} while (0) 包成语句，因此 NOP(n); 可直接作为独立语句使用。
 *------------------------------------------------------------------------*/
#define NOP1()  STC_NOP()
#define NOP2()  do { NOP1(); NOP1(); } while (0)
#define NOP3()  do { NOP2(); NOP1(); } while (0)
#define NOP4()  do { NOP3(); NOP1(); } while (0)
#define NOP5()  do { NOP4(); NOP1(); } while (0)
#define NOP6()  do { NOP5(); NOP1(); } while (0)
#define NOP7()  do { NOP6(); NOP1(); } while (0)
#define NOP8()  do { NOP7(); NOP1(); } while (0)
#define NOP9()  do { NOP8(); NOP1(); } while (0)
#define NOP10()  do { NOP9(); NOP1(); } while (0)
#define NOP11()  do { NOP10(); NOP1(); } while (0)
#define NOP12()  do { NOP11(); NOP1(); } while (0)
#define NOP13()  do { NOP12(); NOP1(); } while (0)
#define NOP14()  do { NOP13(); NOP1(); } while (0)
#define NOP15()  do { NOP14(); NOP1(); } while (0)
#define NOP16()  do { NOP15(); NOP1(); } while (0)
#define NOP17()  do { NOP16(); NOP1(); } while (0)
#define NOP18()  do { NOP17(); NOP1(); } while (0)
#define NOP19()  do { NOP18(); NOP1(); } while (0)
#define NOP20()  do { NOP19(); NOP1(); } while (0)
#define NOP21()  do { NOP20(); NOP1(); } while (0)
#define NOP22()  do { NOP21(); NOP1(); } while (0)
#define NOP23()  do { NOP22(); NOP1(); } while (0)
#define NOP24()  do { NOP23(); NOP1(); } while (0)
#define NOP25()  do { NOP24(); NOP1(); } while (0)
#define NOP26()  do { NOP25(); NOP1(); } while (0)
#define NOP27()  do { NOP26(); NOP1(); } while (0)
#define NOP28()  do { NOP27(); NOP1(); } while (0)
#define NOP29()  do { NOP28(); NOP1(); } while (0)
#define NOP30()  do { NOP29(); NOP1(); } while (0)
#define NOP31()  do { NOP30(); NOP1(); } while (0)
#define NOP32()  do { NOP31(); NOP1(); } while (0)
#define NOP33()  do { NOP32(); NOP1(); } while (0)
#define NOP34()  do { NOP33(); NOP1(); } while (0)
#define NOP35()  do { NOP34(); NOP1(); } while (0)
#define NOP36()  do { NOP35(); NOP1(); } while (0)
#define NOP37()  do { NOP36(); NOP1(); } while (0)
#define NOP38()  do { NOP37(); NOP1(); } while (0)
#define NOP39()  do { NOP38(); NOP1(); } while (0)
#define NOP40()  do { NOP39(); NOP1(); } while (0)
#define NOP(N)  NOP##N()


/////////////////////////////////////////////////

#endif /* STC8H_SFR_H */
