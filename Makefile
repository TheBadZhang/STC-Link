# STC-Link —— Makefile（SDCC mcs51）
#
# 用法：
#   1) 设置 SDCC 环境变量（SDCC 的 bin 目录，需同时含 sdcc 与 cc1）：
#        Windows:  $env:SDCC_BIN = "C:/.../sdcc/bin"
#        Linux:    export SDCC_BIN=/path/to/sdcc/bin
#   2) make                 # 构建两个镜像（输出在 build/）
#      make stc-link        # 只构建完整镜像
#      make stc-link-lite   # 只构建精简镜像
#      make clean           # 删除 build/
#
# 可覆盖变量：FOSC=45158400（主频，必须与 STC-ISP 的 IRC 一致）

ifeq ($(OS),Windows_NT)
EXE := .exe
SHELL := cmd.exe
MKDIR = if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"
RM_BUILD = if exist build rmdir /s /q build
else
EXE :=
SHELL := /bin/sh
MKDIR = mkdir -p "$(1)"
RM_BUILD = rm -rf build
endif

.DEFAULT_GOAL := all

SDCC_BIN ?=
ifeq ($(strip $(SDCC_BIN)),)
$(error 未设置 SDCC_BIN：请先设置 SDCC 的 bin 目录（需同时包含 sdcc 与 cc1），再运行 make)
endif

SDCC := $(SDCC_BIN)/sdcc$(EXE)

# sdcc 需要按名字启动自带的 cc1/sdcpp：把 SDCC bin 放到子进程 PATH 最前面
ifeq ($(OS),Windows_NT)
export PATH := $(subst /,\,$(SDCC_BIN));$(PATH)
else
export PATH := $(SDCC_BIN):$(PATH)
endif
OUTDIR := build
OBJDIR := build/obj
FOSC ?= 45158400

SRCDIR := src
INCLUDES := -I$(SRCDIR)
COMMON_CFLAGS := -mmcs51 --std=c11 --model-large --disable-warning 110 \
                 $(INCLUDES) -DMAIN_Fosc=$(FOSC)UL
COMMON_LDFLAGS := -mmcs51 --model-large --iram-size 256 \
                  --xram-size 8192 --out-fmt-ihx

# 完整镜像：DAP v2 bulk + CDC ACM；完整命令层 DAP.c；3 MHz 汇编 SWD 快路径；速度优先
FULL_SRCS := $(SRCDIR)/main.c $(SRCDIR)/cdc_bridge.c $(SRCDIR)/board.c \
             $(SRCDIR)/swd_phys.c $(SRCDIR)/swd_fast.c $(SRCDIR)/usb_desc.c \
             $(SRCDIR)/stc_usb_dev.c $(SRCDIR)/DAP.c
FULL_CFLAGS := $(COMMON_CFLAGS) -DDAP_LITE=0 -DDAP_VARIANT_CDC=1 -DSWD_UNROLL=1 \
               --stack-auto --opt-code-speed
FULL_LDFLAGS := $(COMMON_LDFLAGS) --code-size 65536 --stack-auto

# 精简镜像：仅 DAP v2 bulk；命令层与主程序合并为 main_lite.c；3M 紧凑汇编快路径；体积优先
# Flash 硬上限 12 KiB（12,288 B）；MCU 实际有 64 KiB，但本项目按 12 KiB 预算约束
LITE_SRCS := $(SRCDIR)/main_lite.c $(SRCDIR)/board.c $(SRCDIR)/swd_phys.c \
             $(SRCDIR)/swd_fast_lite.c $(SRCDIR)/usb_desc.c $(SRCDIR)/stc_usb_dev.c
LITE_CFLAGS := $(COMMON_CFLAGS) -DDAP_LITE=1 -DDAP_VARIANT_CDC=0 --opt-code-size
LITE_LDFLAGS := $(COMMON_LDFLAGS) --code-size 12288

# obj_rule 里用 CFLAGS_<profile> 取编译参数
CFLAGS_full := $(FULL_CFLAGS)
CFLAGS_lite := $(LITE_CFLAGS)

FULL_OBJS := $(foreach s,$(FULL_SRCS),$(OBJDIR)/full/$(notdir $(s:.c=.rel)))
LITE_OBJS := $(foreach s,$(LITE_SRCS),$(OBJDIR)/lite/$(notdir $(s:.c=.rel)))

define obj_rule
$(OBJDIR)/$(1)/$(notdir $(2:.c=.rel)): $(2) Makefile
	@$(call MKDIR,$(OBJDIR)/$(1))
	$(SDCC) $(CFLAGS_$(1)) -c $(2) -o $$@
endef

$(foreach s,$(FULL_SRCS),$(eval $(call obj_rule,full,$(s))))
$(foreach s,$(LITE_SRCS),$(eval $(call obj_rule,lite,$(s))))

.PHONY: all clean stc-link stc-link-lite help

all: stc-link stc-link-lite

stc-link: $(OUTDIR)/stc-link.hex
stc-link-lite: $(OUTDIR)/stc-link-lite.hex

$(OUTDIR)/stc-link.hex: $(FULL_OBJS)
	@$(call MKDIR,$(OUTDIR))
	$(SDCC) $(FULL_LDFLAGS) $(FULL_OBJS) -o $@
	@echo "-> $@"

$(OUTDIR)/stc-link-lite.hex: $(LITE_OBJS)
	@$(call MKDIR,$(OUTDIR))
	$(SDCC) $(LITE_LDFLAGS) $(LITE_OBJS) -o $@
	@echo "-> $@"

clean:
	$(RM_BUILD)

help:
	@echo "make [all|stc-link|stc-link-lite|clean] SDCC_BIN=<SDCC bin 目录> [FOSC=45158400]"
