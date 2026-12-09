# Firmware build for LAUNCHXL-F28379D (CPU1) with TI's C2000 compiler.
#
#   make APP=buck                         synchronous buck (default)
#   make APP=inverter                     inverter, open loop (default mode)
#   make APP=inverter MODE=closed         inverter, closed loop
#   make MEM=ram                          RAM build for quick debugging
#   make test                             host-side unit tests + simulation
#
# Point these at your installations (or pass them on the command line):
C2000WARE    ?= $(HOME)/ti/C2000Ware
CG_TOOL_ROOT ?= $(HOME)/ti/ccs/tools/compiler/ti-cgt-c2000

APP  ?= buck
MODE ?= open
MEM  ?= flash

# ---------------------------------------------------------------------------
ifeq ($(APP),buck)
  APP_DEF := APP_BUCK
else ifeq ($(APP),inverter)
  APP_DEF := APP_INVERTER
else
  $(error APP must be buck or inverter)
endif

ifeq ($(MODE),closed)
  MODE_DEF := INV_CLOSED_LOOP
else ifeq ($(MODE),open)
  MODE_DEF := INV_OPEN_LOOP
else
  $(error MODE must be open or closed)
endif

DEVICE_DIR := $(C2000WARE)/device_support/f2837xd
DRIVERLIB  := $(C2000WARE)/driverlib/f2837xd/driverlib

CC  := $(CG_TOOL_ROOT)/bin/cl2000
HEX := $(CG_TOOL_ROOT)/bin/hex2000

BUILD  := build/$(APP)$(if $(filter inverter,$(APP)),_$(MODE))_$(MEM)
TARGET := $(BUILD)/launchpad_power_$(APP).out

SRCS := src/main.c \
        src/hal/board_f28379d.c \
        src/app/app_buck.c \
        src/app/app_inverter.c \
        src/control/ctrl.c \
        $(DEVICE_DIR)/common/source/device.c
ASMS := $(DEVICE_DIR)/common/source/F2837xD_CodeStartBranch.asm

CFLAGS := -v28 -ml -mt --cla_support=cla1 --float_support=fpu32 \
          --tmu_support=tmu0 --vcu_support=vcu2 --abi=eabi \
          -O2 --fp_mode=relaxed -g \
          --gen_func_subsections=on --gen_data_subsections=on \
          --diag_warning=225 --diag_wrap=off --display_error_number \
          --define=CPU1 --define=_LAUNCHXL_F28379D \
          --define=APP_SELECT=$(APP_DEF) --define=INV_CONTROL_MODE=$(MODE_DEF) \
          -I$(CG_TOOL_ROOT)/include -I$(DRIVERLIB) \
          -I$(DEVICE_DIR)/common/include -Isrc

ifeq ($(MEM),flash)
  CFLAGS  += --define=_FLASH
  LINKCMD := $(DEVICE_DIR)/common/cmd/2837xD_FLASH_lnk_cpu1.cmd
else ifeq ($(MEM),ram)
  LINKCMD := $(DEVICE_DIR)/common/cmd/2837xD_RAM_lnk_cpu1.cmd
else
  $(error MEM must be flash or ram)
endif

LDFLAGS := -z -m$(BUILD)/app.map --stack_size=0x200 --warn_sections \
           --reread_libs --rom_model --entry_point=code_start \
           -i$(CG_TOOL_ROOT)/lib -i$(CG_TOOL_ROOT)/include
LIBS    := $(DRIVERLIB)/ccs/Release/driverlib_eabi.lib -llibc.a

OBJS := $(addprefix $(BUILD)/,$(notdir $(SRCS:.c=.obj) $(ASMS:.asm=.obj)))
vpath %.c   $(sort $(dir $(SRCS)))
vpath %.asm $(sort $(dir $(ASMS)))

.PHONY: all clean test check-env

all: check-env $(TARGET)

check-env:
	@test -x "$(CC)" || { echo "cl2000 not found: set CG_TOOL_ROOT (now $(CG_TOOL_ROOT))"; exit 1; }
	@test -d "$(DRIVERLIB)" || { echo "C2000Ware not found: set C2000WARE (now $(C2000WARE))"; exit 1; }

$(BUILD):
	mkdir -p $@

$(BUILD)/%.obj: %.c src/config.h | $(BUILD)
	$(CC) $(CFLAGS) --obj_directory=$(BUILD) --preproc_with_compile \
	      --preproc_dependency=$(@:.obj=.d) $<

$(BUILD)/%.obj: %.asm | $(BUILD)
	$(CC) $(CFLAGS) --obj_directory=$(BUILD) $<

$(TARGET): $(OBJS) $(LINKCMD)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LINKCMD) $(LIBS)
	@echo "Built $@"

test:
	$(MAKE) -C test

clean:
	rm -rf build
	$(MAKE) -C test clean

-include $(wildcard $(BUILD)/*.d)
