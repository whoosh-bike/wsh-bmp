CROSS_COMPILE ?= arm-none-eabi-
BMP_BOOTLOADER ?=
CC = $(CROSS_COMPILE)gcc
OBJCOPY = $(CROSS_COMPILE)objcopy

CFLAGS += -Istm32/include -Iplatforms/common/stm32 -mcpu=cortex-m4 -mthumb \
	-mfloat-abi=hard -mfpu=fpv4-sp-d16 \
	-DSTM32F4 -I../deps/libopencm3/include -I../deps/bmp-ram-driver/output

LINKER_SCRIPT = platforms/f411/STM32F411.ld
CFLAGS += -DSTM32F411=1

$(info Linker Script: $(LINKER_SCRIPT))

LDFLAGS_BOOT = -lopencm3_stm32f4 \
	-Wl,-T,$(LINKER_SCRIPT) -nostartfiles -lc -lnosys \
	-Wl,-Map=mapfile -mthumb -mcpu=cortex-m4 -Wl,-gc-sections \
	-mfloat-abi=hard -mfpu=fpv4-sp-d16 \
	-L../deps/libopencm3/lib

# CFLAGS += -DFLASH_BASE=0x08000000U

ifeq ($(BMP_BOOTLOADER), 1)
$(info  Load address 0x08004000 for BMPBootloader)
CFLAGS += -DDFU_SERIAL_LENGTH=9 -DWITH_BOOT
APP_START = 0x08004000
else
CFLAGS += -DDFU_SERIAL_LENGTH=13
APP_START = 0x08000000
endif

LDFLAGS = $(LDFLAGS_BOOT)
LDFLAGS +=  -Wl,-Ttext=$(APP_START)
CFLAGS += -DAPP_START=$(APP_START)

VPATH += platforms/common/stm32

SRC += platform.c \
	traceswodecode.c	\
	traceswo.c	\
	serialno.c	\
	timing.c	\
	timing_stm32.c	\

ifneq ($(BMP_BOOTLOADER), 1)
all:	blackmagic.bin
else
all:	blackmagic.bin  blackmagic_dfu.bin blackmagic_dfu.hex
blackmagic_dfu.elf: usbdfu.o dfucore.o dfu_f4.o serialno.o
	$(CC) $^ -o $@ $(LDFLAGS_BOOT)

blackmagic_dfu.bin:    blackmagic_dfu.elf
	$(OBJCOPY) -O binary $^ $@

blackmagic_dfu.hex:    blackmagic_dfu.elf
	$(OBJCOPY) -O ihex $^ $@
endif
host_clean:
	-$(Q)$(RM) blackmagic.bin
