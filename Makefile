PREFIX       ?= riscv64-unknown-elf-
CH32FUN_DIR  ?= third_party/ch32fun
TINYUSB_DIR  ?= third_party/tinyusb
LINUX_DIR    ?= ../linux
MORSE_DIR    ?= ../morse_driver
SDIO_HS      ?= 0
SDIO_DS_HZ   ?= 24000000
SDIO_1BIT    ?= 0
DEBUG_UART   ?= 1
LED_PRESET   ?= LED_PRESET_SINGLE
BUSY_LOW     ?= 0

CC      := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
OBJDUMP := $(PREFIX)objdump
SIZE    := $(PREFIX)size

HOST_CC ?= gcc

TARGET  := ch32-usb-morse
BUILD   := build
OBJ_DIR := $(BUILD)/obj

ARCH_FLAGS := -march=rv32imac_zicsr_zifencei -mabi=ilp32 -msmall-data-limit=8

WARN_APP   := -Wall -Wextra -Werror -Wstrict-prototypes -Wmissing-prototypes
WARN_TUSB  := -Wall -Wextra -Wno-unused-parameter

DEFS := -DCFG_TUSB_MCU=OPT_MCU_CH32V307 \
        -DENABLE_SDIO_HS=$(SDIO_HS) \
        -DSDIO_DS_CLOCK_HZ=$(SDIO_DS_HZ)U \
        -DSDIO_FORCE_1BIT=$(SDIO_1BIT) \
        -DDEBUG_UART=$(DEBUG_UART) \
        -DLED_PRESET=$(LED_PRESET) \
        -DBOARD_BUSY_ACTIVE_LOW=$(BUSY_LOW)

COMMON_CFLAGS := $(ARCH_FLAGS) -Os -flto -ffunction-sections -fdata-sections \
                 -ffreestanding -fno-tree-loop-distribute-patterns -g \
                 -Isrc -isystem src/freestanding_inc -isystem $(CH32FUN_DIR)/ch32fun \
                 -I$(TINYUSB_DIR)/src $(DEFS)

LDFLAGS := $(ARCH_FLAGS) -Os -flto -T $(BUILD)/ch32v305rbt6.ld \
           -nostdlib -nostartfiles \
           -Wl,--gc-sections -Wl,--print-memory-usage \
           -Wl,-Map=$(BUILD)/$(TARGET).map

APP_SRCS := \
	src/board.c \
	src/led.c \
	src/led_logic.c \
	src/main.c \
	src/mini_libc.c \
	src/morse_usb_proto.c \
	src/sdio_hal.c \
	src/sdio_morse.c \
	src/startup_ch32v305.c \
	src/usb_descriptors.c \
	src/usb_morse.c

TUSB_SRCS := \
	$(TINYUSB_DIR)/src/tusb.c \
	$(TINYUSB_DIR)/src/common/tusb_fifo.c \
	$(TINYUSB_DIR)/src/device/usbd.c \
	$(TINYUSB_DIR)/src/portable/wch/usbhs_v1/dcd_wch_usbhs_v1.c

APP_OBJS  := $(patsubst src/%.c,$(OBJ_DIR)/app/%.o,$(APP_SRCS))
TUSB_OBJS := $(patsubst $(TINYUSB_DIR)/src/%.c,$(OBJ_DIR)/tinyusb/%.o,$(TUSB_SRCS))

ALL_OBJS  := $(APP_OBJS) $(TUSB_OBJS)
DEPS      := $(ALL_OBJS:.o=.d)

ELF := $(BUILD)/$(TARGET).elf
BIN := $(BUILD)/$(TARGET).bin
HEX := $(BUILD)/$(TARGET).hex
LST := $(BUILD)/$(TARGET).lst

.PHONY: all clean clean-uml distclean test test-uml flash-isp flash-swd

all: $(ELF) $(BIN) $(HEX)

$(BUILD)/ch32v305rbt6.ld: $(CH32FUN_DIR)/ch32fun/ch32fun.ld
	@mkdir -p $(dir $@)
	$(CC) -E -P -x c -DTARGET_MCU_LD=3 -DMCU_PACKAGE=2 $< -o $@

$(ELF): $(ALL_OBJS) $(BUILD)/ch32v305rbt6.ld
	@mkdir -p $(dir $@)
	$(CC) $(ALL_OBJS) $(LDFLAGS) -o $@
	$(SIZE) $@

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@

$(HEX): $(ELF)
	$(OBJCOPY) -O ihex $< $@

$(LST): $(ELF)
	$(OBJDUMP) -d -S $< > $@

$(OBJ_DIR)/app/mini_libc.o: src/mini_libc.c
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(COMMON_CFLAGS) $(WARN_APP) -fno-lto -fno-builtin -MMD -MP -c $< -o $@

$(OBJ_DIR)/app/startup_ch32v305.o: src/startup_ch32v305.c
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(COMMON_CFLAGS) $(WARN_APP) -fno-lto -MMD -MP -c $< -o $@

$(OBJ_DIR)/app/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(COMMON_CFLAGS) $(WARN_APP) -MMD -MP -c $< -o $@

$(OBJ_DIR)/tinyusb/%.o: $(TINYUSB_DIR)/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(COMMON_CFLAGS) $(WARN_TUSB) -MMD -MP -c $< -o $@

test: $(BUILD)/test_morse_usb_proto $(BUILD)/test_usb_descriptors $(BUILD)/test_sdio_hal_math $(BUILD)/test_led_logic
	./$(BUILD)/test_morse_usb_proto
	./$(BUILD)/test_usb_descriptors
	./$(BUILD)/test_sdio_hal_math
	./$(BUILD)/test_led_logic

$(BUILD)/test_morse_usb_proto: tests/test_morse_usb_proto.c src/morse_usb_proto.c src/morse_usb_proto.h src/sdio_morse.c src/sdio_morse.h src/sdio_hal.h
	@mkdir -p $(dir $@)
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
		-Isrc src/morse_usb_proto.c src/sdio_morse.c tests/test_morse_usb_proto.c -o $@

$(BUILD)/test_usb_descriptors: tests/test_usb_descriptors.c src/usb_descriptors.c tests/host_inc/board.h src/tusb_config.h
	@mkdir -p $(dir $@)
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
		-DCFG_TUSB_MCU=OPT_MCU_NONE -DTUP_DCD_ENDPOINT_MAX=8 \
		-isystem $(TINYUSB_DIR)/src -Itests/host_inc -Isrc \
		src/usb_descriptors.c tests/test_usb_descriptors.c -o $@

$(BUILD)/test_sdio_hal_math: tests/test_sdio_hal_math.c src/sdio_hal_math.h
	@mkdir -p $(dir $@)
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
		-Isrc tests/test_sdio_hal_math.c -o $@

$(BUILD)/test_led_logic: tests/test_led_logic.c src/led_logic.c src/led_logic.h
	@mkdir -p $(dir $@)
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -Wstrict-prototypes -Wmissing-prototypes \
		-fsanitize=address,undefined -Isrc src/led_logic.c tests/test_led_logic.c -o $@

$(BUILD)/uml/kbuild/morse.ko: tests/uml/build_uml_kernel.sh $(MORSE_DIR)/usb.c
	bash tests/uml/build_uml_kernel.sh $(LINUX_DIR) $(MORSE_DIR) $(BUILD)/uml/kbuild

$(BUILD)/uml/uml_morse_init: tests/uml/uml_morse_init.c src/morse_usb_proto.c src/morse_usb_proto.h \
                             src/sdio_morse.c src/sdio_morse.h src/sdio_hal.h \
                             src/usb_descriptors.c tests/host_inc/board.h src/tusb_config.h
	@mkdir -p $(dir $@)
	$(HOST_CC) -std=gnu11 -static -O1 -g -Wall -Wextra -Werror -pthread \
		-DCFG_TUSB_MCU=OPT_MCU_NONE -DTUP_DCD_ENDPOINT_MAX=8 \
		-isystem $(TINYUSB_DIR)/src -Itests/host_inc -Isrc \
		src/morse_usb_proto.c src/sdio_morse.c src/usb_descriptors.c \
		tests/uml/uml_morse_init.c -o $@

test-uml: $(BUILD)/uml/kbuild/morse.ko $(BUILD)/uml/uml_morse_init tests/uml/run_uml_test.py
	python3 tests/uml/run_uml_test.py $(BUILD)/uml/kbuild/linux $(BUILD)/uml/kbuild/morse.ko $(BUILD)/uml/uml_morse_init $(BUILD)/uml/initramfs.cpio

flash-isp: $(BIN)
	wchisp flash $(BIN)

flash-swd: $(BIN)
	minichlink -w $(BIN) flash -b

clean:
	rm -rf $(OBJ_DIR) $(ELF) $(BIN) $(HEX) $(LST) $(BUILD)/$(TARGET).map \
		$(BUILD)/ch32v305rbt6.ld \
		$(BUILD)/test_morse_usb_proto $(BUILD)/test_usb_descriptors \
		$(BUILD)/test_sdio_hal_math $(BUILD)/test_led_logic \
		$(BUILD)/uml/uml_morse_init $(BUILD)/uml/initramfs.cpio

clean-uml:
	rm -rf $(BUILD)/uml

distclean: clean clean-uml
	rm -rf $(BUILD)

-include $(DEPS)
