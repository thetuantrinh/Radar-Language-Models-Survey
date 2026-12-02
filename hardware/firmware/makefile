#
# IWRL6432AOPEVM micro-Doppler on HWA 1.2 + M1 contrastive radar-text matcher (int8 CMSIS-NN encoder +
# label bank of offline text embeddings) + INA228 energy measurement -> UART   (command-line build)
# Derived from the TI example iwrl6432aop_udoppler_gesture: radar chain, preprocessing and timing method unchanged.
#
# Build (from this folder, Windows):
#   C:\ti\ccs2051\ccs\utils\bin\gmake.exe all
# Options (examples):
#   gmake all                          # default: the built-in profile + matcher start at power-up
#   gmake all UDOP_AUTOSTART=0         # wait for a .cfg on the CLI UART instead
#   gmake all UDOP_BOOT_SELFTEST=1 BUILD_DIR=build_selftest   # run udopSelfTest at power-up (no RF/UART input)
#
# Output: build/m1_textmatch_aop.release.appimage (flash with arprog_cmdline.py / UniFlash)
#         build/m1_textmatch_aop.release.out      (load with CCS + XDS110)
#         build/m1_textmatch_aop.release.map      (memory report: python ../host/m1_memory.py)
#
# The same sources build in CCS: import ccs_project/example.projectspec (see ../README.md).
#

MCU_PLUS_SDK_PATH     ?= C:/ti/MMWAVE_L_SDK_05_05_04_02
CGT_TI_ARM_CLANG_PATH ?= C:/ti/ti_cgt_arm_llvm_3.2.2.LTS
SYSCFG_PATH           ?= C:/ti/sysconfig_1.20.0
# mmWave TinyRadar Studio V2.2: Arm CMSIS-NN headers + prebuilt library (cmsisnn_lib_full)
NN_ROOT               ?= C:/ti/TinyRadarStudio/V2.2   # set to your mmWave TinyRadar Studio V2.2 folder
CYGWIN_PATH           ?= C:/ti/ccs2051/ccs/utils/cygwin

MMW_DFP_PATH = $(MCU_PLUS_SDK_PATH)/firmware/mmwave_dfp

UDOP_AUTOSTART ?= 1
UDOP_BOOT_SELFTEST ?= 0

PROFILE := release

ifeq ($(OS),Windows_NT)
    SHELL    = cmd.exe
    EXE_EXT  = .exe
    MKDIR    = $(CYGWIN_PATH)/mkdir -p
    RMDIR    = $(CYGWIN_PATH)/rm -rf
    RM       = $(CYGWIN_PATH)/rm -f
else
    MKDIR    = mkdir -p
    RMDIR    = rm -rf
    RM       = rm -f
endif

CC  = $(CGT_TI_ARM_CLANG_PATH)/bin/tiarmclang
LNK = $(CGT_TI_ARM_CLANG_PATH)/bin/tiarmclang

SYSCFG_NODE       = $(SYSCFG_PATH)/nodejs/node
SYSCFG_CLI        = $(SYSCFG_PATH)/dist/cli.js
SYSCFG_SDKPRODUCT = $(MCU_PLUS_SDK_PATH)/.metadata/product.json

SRC_DIR    = src
MODEL_DIR  = model
NN_LIB_DIR = $(NN_ROOT)/cmsisnn_lib_full/lib
NN_LIB     = $(NN_LIB_DIR)/cmsisnn_full.m4f.ti-arm-clang.$(PROFILE).lib
BUILD_DIR ?= build
GEN_DIR    = $(BUILD_DIR)/generated
OBJ_DIR    = $(BUILD_DIR)/obj
NAME       = m1_textmatch_aop.$(PROFILE)
OUTNAME    = $(BUILD_DIR)/$(NAME).out
MAPNAME    = $(BUILD_DIR)/$(NAME).map
APPIMAGE   = $(BUILD_DIR)/$(NAME).appimage
RPRC_TMP   = $(BUILD_DIR)/$(NAME)_rprc.bin
IMAGE_TMP  = $(BUILD_DIR)/$(NAME)_temp.appimage
BSS_RPRC_BIN = $(MMW_DFP_PATH)/rfsfirmware/xWRL6432_AOP/mmwave_rfs_patch_rprc.bin

APP_SRCS = \
	$(SRC_DIR)/main.c \
	$(SRC_DIR)/udop_app.c \
	$(SRC_DIR)/udop_cli.c \
	$(SRC_DIR)/udop_stream.c \
	$(SRC_DIR)/udop_hwa.c \
	$(SRC_DIR)/m1.c \
	$(SRC_DIR)/m1_core.c \
	$(SRC_DIR)/ina_meas.c \
	$(SRC_DIR)/gest_core.c \
	$(SRC_DIR)/diag.c \
	$(MODEL_DIR)/model.c

GEN_SRCS = \
	$(GEN_DIR)/ti_drivers_config.c \
	$(GEN_DIR)/ti_drivers_open_close.c \
	$(GEN_DIR)/ti_board_config.c \
	$(GEN_DIR)/ti_board_open_close.c \
	$(GEN_DIR)/ti_dpl_config.c \
	$(GEN_DIR)/ti_pinmux_config.c \
	$(GEN_DIR)/ti_power_clock_config.c

INCLUDES = \
	-I$(CGT_TI_ARM_CLANG_PATH)/include/c \
	-I$(MCU_PLUS_SDK_PATH)/source \
	-I$(MCU_PLUS_SDK_PATH)/source/kernel/freertos/FreeRTOS-Kernel/include \
	-I$(MCU_PLUS_SDK_PATH)/source/kernel/freertos/portable/TI_ARM_CLANG/ARM_CM4F \
	-I$(MCU_PLUS_SDK_PATH)/source/kernel/freertos/config/xwrL64xx/m4f \
	-I$(MMW_DFP_PATH) \
	-I$(SRC_DIR) \
	-I$(MODEL_DIR) \
	-I$(NN_ROOT)/third_party/CMSIS-NN/Include \
	-I$(GEN_DIR)

DEFINES = \
	-DSOC_XWRL64XX \
	-DUDOP_AUTOSTART=$(UDOP_AUTOSTART)U \
	-DUDOP_BOOT_SELFTEST=$(UDOP_BOOT_SELFTEST)U

CFLAGS = \
	-mcpu=cortex-m4 \
	-mfloat-abi=hard \
	-mno-unaligned-access \
	-mthumb \
	-Wall \
	-Werror \
	-g \
	-Wno-gnu-variable-sized-type-not-at-end \
	-Wno-unused-function

LIBS_PATH = \
	-Wl,-i$(MCU_PLUS_SDK_PATH)/source/kernel/freertos/lib \
	-Wl,-i$(MCU_PLUS_SDK_PATH)/source/drivers/lib \
	-Wl,-i$(MCU_PLUS_SDK_PATH)/source/board/lib \
	-Wl,-i$(MCU_PLUS_SDK_PATH)/source/control/lib \
	-Wl,-i$(MCU_PLUS_SDK_PATH)/source/utils/lib \
	-Wl,-i$(MMW_DFP_PATH)/mmwavelink/lib/xWRLx432 \
	-Wl,-i$(MMW_DFP_PATH)/fecsslib/lib/xWRLx432 \
	-Wl,-i$(NN_LIB_DIR) \
	-Wl,-i$(CGT_TI_ARM_CLANG_PATH)/lib

# HWA/EDMA drivers come from the drivers library; no datapath (DPU) library is needed
LIBS = \
	-lcmsisnn_full.m4f.ti-arm-clang.$(PROFILE).lib \
	-lfreertos.xwrL64xx.m4f.ti-arm-clang.$(PROFILE).lib \
	-ldrivers.xwrL64xx.m4f.ti-arm-clang.$(PROFILE).lib \
	-lboard.xwrL64xx.m4f.ti-arm-clang.$(PROFILE).lib \
	-lcontrol.xwrL64xx.m4f.ti-arm-clang.$(PROFILE).lib \
	-lutils.xwrL64xx.m4f.ti-arm-clang.$(PROFILE).lib \
	-lmmwavelink_m4.lib \
	-lfecss_rom_m4.lib \
	-lfecss_patch_m4.lib \
	-llibc.a

LFLAGS = \
	-Wl,--ram_model \
	-Wl,--reread_libs \
	-Wl,--warn_sections

OBJS = $(addprefix $(OBJ_DIR)/, $(notdir $(APP_SRCS:.c=.obj) $(GEN_SRCS:.c=.obj)))

vpath %.c $(SRC_DIR) $(MODEL_DIR) $(GEN_DIR)

# Boot image tools
OUTRPRC              = $(MCU_PLUS_SDK_PATH)/tools/boot/out2rprc/out2rprc.exe
MULTI_CORE_IMAGE_GEN = $(MCU_PLUS_SDK_PATH)/tools/boot/multicoreImageGen/MulticoreImageGen$(EXE_EXT)
CRC_MULTI_CORE_IMAGE_GEN = $(MCU_PLUS_SDK_PATH)/tools/boot/crcMulticoreImageGen/crcMulticoreimage$(EXE_EXT)
APPEND_CRC           = $(MCU_PLUS_SDK_PATH)/tools/boot/appendBinCrc/appendBinCrc$(EXE_EXT)
BOOT_MODE            = 0
BOOT_VECTOR_ADDRESS  = 0x400000
SH_MEM_CONFIG        = 0
APPS_FLAGS           = 0x35510000
RFS_FLAGS            = 0xb5510000

.PHONY: all clean syscfg
.NOTPARALLEL:

all: $(APPIMAGE)

$(GEN_DIR)/ti_drivers_config.h: $(SRC_DIR)/example.syscfg
	@echo Generating SysConfig files ...
	$(SYSCFG_NODE) $(SYSCFG_CLI) --product $(SYSCFG_SDKPRODUCT) --context m4fss0-0 --part Default --package AOP --output $(GEN_DIR) $(SRC_DIR)/example.syscfg

syscfg: $(GEN_DIR)/ti_drivers_config.h

$(GEN_SRCS): $(GEN_DIR)/ti_drivers_config.h

$(OBJ_DIR):
	$(MKDIR) $(OBJ_DIR)

# -Os for every file, the same as the CCS Release configuration (ti-arm-clang/example.projectspec), so the
# timing and energy figures do not depend on which build produced the image. -O3 for everything does not fit
# the 480 KB of M4F RAM; the CMSIS-NN kernels (>99 % of the MACs) come precompiled from cmsisnn_lib_full.
OPT ?= -Os

$(OBJ_DIR)/%.obj: %.c $(GEN_DIR)/ti_drivers_config.h $(SRC_DIR)/udop.h $(SRC_DIR)/m1.h $(SRC_DIR)/m1_core.h $(SRC_DIR)/ina_meas.h $(SRC_DIR)/gest_core.h $(SRC_DIR)/gest_cfg.h $(MODEL_DIR)/model.h $(MODEL_DIR)/m1_bank.h makefile | $(OBJ_DIR)
	@echo Compiling: $<
	$(CC) -c $(CFLAGS) $(OPT) $(INCLUDES) $(DEFINES) -o $@ $<

# CMSIS-NN library of TinyRadar Studio V2.2 (built once)
$(NN_LIB):
	$(MAKE) -C $(NN_ROOT)/cmsisnn_lib_full all PROFILE=$(PROFILE) CG_TOOL_ROOT=$(CGT_TI_ARM_CLANG_PATH)

$(OUTNAME): $(OBJS) $(SRC_DIR)/linker.cmd $(NN_LIB)
	@echo Linking: $@
	$(LNK) $(CFLAGS) $(LFLAGS) $(LIBS_PATH) -Wl,-m=$(MAPNAME) -o $@ $(OBJS) $(LIBS) $(SRC_DIR)/linker.cmd

$(APPIMAGE): $(OUTNAME)
	@echo Boot image: $@
	$(OUTRPRC) $(OUTNAME) $(RPRC_TMP) > $(BUILD_DIR)/bootimage_log.txt
	$(MULTI_CORE_IMAGE_GEN) LE $(BOOT_MODE) $(BOOT_VECTOR_ADDRESS) $(SH_MEM_CONFIG) $(APPIMAGE) $(APPS_FLAGS) $(RPRC_TMP) $(RFS_FLAGS) $(BSS_RPRC_BIN) >> $(BUILD_DIR)/bootimage_log.txt
	$(CRC_MULTI_CORE_IMAGE_GEN) $(APPIMAGE) $(IMAGE_TMP) >> $(BUILD_DIR)/bootimage_log.txt
	$(APPEND_CRC) $(APPIMAGE) >> $(BUILD_DIR)/bootimage_log.txt
	$(RM) $(IMAGE_TMP) $(RPRC_TMP)
	@echo Done: $@

clean:
	$(RMDIR) $(BUILD_DIR)
