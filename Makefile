# Top-level Makefile for MINIX 1 (8086/8088)
#
# Usage:
#   make              - Build the bootable MINIX 1 'image' (requires 16-bit 8086 toolchain)
#   make ARCH=at      - Build for IBM PC/AT (uses at_wini.c instead of xt_wini.c)
#   make host-tools   - Build host utilities (tools/build, tools/mkfs)
#   make run          - Boot 'image' in QEMU (qemu-system-i386)
#   make avr-boot     - Build the Uno kernel with writable flash filesystem
#   make avr-image    - Create an Intel HEX image for ISP programming
#   make avr-run      - Boot the Uno image in QEMU
#   make clean        - Remove all build artifacts

ARCH     ?= xt
WINI_SRC := kernel/$(ARCH)_wini.c

# 16-bit 8086 target toolchain (e.g., dev86: bcc/as86/ld86 or ACK: cc/as/ld)
CC86     ?= bcc
AS86     ?= as86
LD86     ?= ld86
AR86     ?= ar

# Host C compiler for build/mkfs utilities
HOST_CC  ?= cc
HOST_CFLAGS ?= -O
AVR_CC   ?= avr-gcc
AVR_OBJCOPY ?= avr-objcopy
AVR_MCU  ?= atmega328p
AVR_CFLAGS ?= -mmcu=$(AVR_MCU) -std=gnu89 -Os -Wall -Wextra -ffreestanding -fno-builtin

INCLUDES := -Iinclude -Ih
AVR_INCLUDES := -Iinclude -Ih -Ikernel
CFLAGS86 ?= -0 -Di8088 -O $(INCLUDES)
ASFLAGS86 ?= -0

# Directories
LIB_DIR    := lib
KERNEL_DIR := kernel
MM_DIR     := mm
FS_DIR     := fs
TOOLS_DIR  := tools

# Library sources (head.s, end.s, crtso.s are linked standalone, not archived)
LIB_STANDALONE_S := $(LIB_DIR)/head.s $(LIB_DIR)/end.s $(LIB_DIR)/crtso.s
LIB_STANDALONE_O := $(LIB_STANDALONE_S:.s=.o)
LIB_S_SRCS := $(filter-out $(LIB_STANDALONE_S), $(wildcard $(LIB_DIR)/*.s))
LIB_C_SRCS := $(wildcard $(LIB_DIR)/*.c)
LIB_OBJS   := $(LIB_S_SRCS:.s=.o) $(LIB_C_SRCS:.c=.o)
LIBC       := $(LIB_DIR)/libc.a

# Kernel objects
KERNEL_C_SRCS := main.c proc.c system.c tty.c clock.c memory.c floppy.c \
                 wini.c printer.c table.c dmp.c
KERNEL_S_SRCS := mpx88.s klib88.s
KERNEL_OBJS   := $(addprefix $(KERNEL_DIR)/, $(KERNEL_S_SRCS:.s=.o) $(KERNEL_C_SRCS:.c=.o))
KERNEL_BIN    := $(KERNEL_DIR)/kernel

# Memory Manager (MM) objects
MM_C_SRCS := main.c forkexit.c break.c exec.c signal.c getset.c \
             alloc.c utility.c table.c putc.c
MM_OBJS   := $(addprefix $(MM_DIR)/, $(MM_C_SRCS:.c=.o))
MM_BIN    := $(MM_DIR)/mm

# File System (FS) objects
FS_C_SRCS := main.c open.c read.c write.c pipe.c device.c \
             path.c mount.c link.c super.c inode.c cache.c filedes.c \
             stadir.c protect.c time.c misc.c utility.c table.c putc.c
FS_OBJS   := $(addprefix $(FS_DIR)/, $(FS_C_SRCS:.c=.o))
FS_BIN    := $(FS_DIR)/fs

# Tools & Boot image
INIT_BIN     := $(TOOLS_DIR)/init
FSCK_BIN     := $(TOOLS_DIR)/fsck
BOOTBLOK_BIN := $(TOOLS_DIR)/bootblok
BUILD_BIN    := $(TOOLS_DIR)/build
MKFS_BIN     := $(TOOLS_DIR)/mkfs
IMAGE        := image

.PHONY: all check-tools host-tools lib kernel mm fs tools image run avr-core avr-boot avr-image avr-run clean

all: check-tools $(IMAGE)

check-tools:
	@command -v $(CC86) >/dev/null 2>&1 || { \
		echo "Error: 16-bit 8086 C compiler '$(CC86)' not found."; \
		echo "MINIX 1 requires a 16-bit 8086 toolchain (e.g. dev86: bcc/as86/ld86, or ACK)."; \
		echo "Override with: make CC86=<cc> AS86=<as> LD86=<ld>"; \
		exit 1; \
	}
	@command -v $(AS86) >/dev/null 2>&1 || { \
		echo "Error: 16-bit 8086 assembler '$(AS86)' not found."; \
		exit 1; \
	}
	@command -v $(LD86) >/dev/null 2>&1 || { \
		echo "Error: 16-bit 8086 linker '$(LD86)' not found."; \
		exit 1; \
	}

host-tools: $(BUILD_BIN) $(MKFS_BIN)

lib: check-tools $(LIBC) $(LIB_STANDALONE_O)

kernel: check-tools $(KERNEL_BIN)

mm: check-tools $(MM_BIN)

fs: check-tools $(FS_BIN)

tools: check-tools $(INIT_BIN) $(BOOTBLOK_BIN) $(FSCK_BIN) $(BUILD_BIN) $(MKFS_BIN)

# --- Host utilities ---
$(BUILD_BIN): $(TOOLS_DIR)/build.c
	$(HOST_CC) $(HOST_CFLAGS) -o $@ $<

$(MKFS_BIN): $(TOOLS_DIR)/mkfs.c
	$(HOST_CC) $(HOST_CFLAGS) -DUNIX -o $@ $<

# --- C Library ---
$(LIB_DIR)/%.o: $(LIB_DIR)/%.c
	$(CC86) $(CFLAGS86) -c -o $@ $<

$(LIB_DIR)/%.o: $(LIB_DIR)/%.s
	$(AS86) $(ASFLAGS86) -o $@ $<

$(LIBC): $(LIB_OBJS)
	rm -f $@
	$(AR86) r $@ $(LIB_OBJS)

# --- Kernel ---
$(KERNEL_DIR)/wini.c: $(WINI_SRC)
	cp $< $@

$(KERNEL_DIR)/%.o: $(KERNEL_DIR)/%.c
	$(CC86) $(CFLAGS86) -I$(KERNEL_DIR) -c -o $@ $<

$(KERNEL_DIR)/%.o: $(KERNEL_DIR)/%.s
	$(AS86) $(ASFLAGS86) -o $@ $<

$(KERNEL_BIN): $(KERNEL_OBJS) $(LIBC) $(LIB_DIR)/end.o
	$(LD86) -o $@ $(KERNEL_OBJS) $(LIBC) $(LIB_DIR)/end.o

# --- Memory Manager ---
$(MM_DIR)/%.o: $(MM_DIR)/%.c
	$(CC86) $(CFLAGS86) -I$(MM_DIR) -c -o $@ $<

$(MM_BIN): $(LIB_DIR)/head.o $(MM_OBJS) $(LIBC) $(LIB_DIR)/end.o
	$(LD86) -o $@ $(LIB_DIR)/head.o $(MM_OBJS) $(LIBC) $(LIB_DIR)/end.o

# --- File System ---
$(FS_DIR)/%.o: $(FS_DIR)/%.c
	$(CC86) $(CFLAGS86) -I$(FS_DIR) -c -o $@ $<

$(FS_BIN): $(LIB_DIR)/head.o $(FS_OBJS) $(LIBC) $(LIB_DIR)/end.o
	$(LD86) -o $@ $(LIB_DIR)/head.o $(FS_OBJS) $(LIBC) $(LIB_DIR)/end.o

# --- Bootable Tools ---
$(TOOLS_DIR)/init.o: $(TOOLS_DIR)/init.c
	$(CC86) $(CFLAGS86) -c -o $@ $<

$(INIT_BIN): $(LIB_DIR)/head.o $(TOOLS_DIR)/init.o $(LIBC) $(LIB_DIR)/end.o
	$(LD86) -o $@ $(LIB_DIR)/head.o $(TOOLS_DIR)/init.o $(LIBC) $(LIB_DIR)/end.o

$(TOOLS_DIR)/fsck.o: $(TOOLS_DIR)/fsck.c
	$(CC86) $(CFLAGS86) -c -o $@ $<

$(TOOLS_DIR)/fsck1.o: $(TOOLS_DIR)/fsck1.s
	$(AS86) $(ASFLAGS86) -o $@ $<

$(FSCK_BIN): $(TOOLS_DIR)/fsck1.o $(TOOLS_DIR)/fsck.o $(LIBC) $(LIB_DIR)/end.o
	$(LD86) -o $@ $(TOOLS_DIR)/fsck1.o $(TOOLS_DIR)/fsck.o $(LIBC) $(LIB_DIR)/end.o

$(BOOTBLOK_BIN): $(TOOLS_DIR)/bootblok.s
	$(AS86) $(ASFLAGS86) -o $(TOOLS_DIR)/bootblok.o $<
	$(LD86) -s -o $(TOOLS_DIR)/bootblok.out $(TOOLS_DIR)/bootblok.o
	dd if=$(TOOLS_DIR)/bootblok.out of=$@ bs=32 skip=1 count=16 2>/dev/null
	rm -f $(TOOLS_DIR)/bootblok.o $(TOOLS_DIR)/bootblok.out

# --- Boot Image ---
$(IMAGE): $(BUILD_BIN) $(BOOTBLOK_BIN) $(KERNEL_BIN) $(MM_BIN) $(FS_BIN) $(INIT_BIN) $(FSCK_BIN)
	$(BUILD_BIN) $(BOOTBLOK_BIN) $(KERNEL_BIN) $(MM_BIN) $(FS_BIN) $(INIT_BIN) $(FSCK_BIN) $@

# --- Run in QEMU ---
run: $(IMAGE)
	qemu-system-i386 -fda $(IMAGE) -boot a

# --- Original MINIX kernel core for AVR (shared address space) ---
avr-core: kernel/proc-avr.o kernel/system-avr.o kernel/clock-avr.o kernel/tty-avr.o kernel/vfs-avr.o kernel/flashfs-avr.o kernel/busybox-avr.o kernel/table-avr.o

kernel/proc-avr.o: kernel/proc.c kernel/const.h kernel/proc.h kernel/glo.h kernel/type.h h/type.h
	$(AVR_CC) $(AVR_CFLAGS) $(AVR_INCLUDES) -c -o $@ $<

kernel/system-avr.o: kernel/system.c kernel/const.h kernel/proc.h kernel/glo.h kernel/type.h h/type.h
	$(AVR_CC) $(AVR_CFLAGS) $(AVR_INCLUDES) -c -o $@ $<

kernel/clock-avr.o: kernel/clock.c kernel/const.h kernel/proc.h kernel/glo.h kernel/type.h h/type.h
	$(AVR_CC) $(AVR_CFLAGS) $(AVR_INCLUDES) -c -o $@ $<

kernel/tty-avr.o: kernel/tty.c kernel/const.h kernel/proc.h kernel/glo.h kernel/type.h kernel/vfs.h kernel/flashfs.h h/type.h h/sgtty.h
	$(AVR_CC) $(AVR_CFLAGS) $(AVR_INCLUDES) -c -o $@ $<

kernel/vfs-avr.o: kernel/vfs.c kernel/vfs.h kernel/flashfs.h
	$(AVR_CC) $(AVR_CFLAGS) $(AVR_INCLUDES) -c -o $@ $<

kernel/flashfs-avr.o: kernel/flashfs.c kernel/flashfs.h
	$(AVR_CC) $(AVR_CFLAGS) $(AVR_INCLUDES) -c -o $@ $<

kernel/flashfs-qemu-avr.o: kernel/flashfs.c kernel/flashfs.h
	$(AVR_CC) $(AVR_CFLAGS) -DAVR_QEMU_NO_SPM $(AVR_INCLUDES) -c -o $@ $<

kernel/busybox-avr.o: kernel/busybox.c kernel/vfs.h kernel/flashfs.h
	$(AVR_CC) $(AVR_CFLAGS) $(AVR_INCLUDES) -c -o $@ $<

kernel/table-avr.o: kernel/table.c kernel/const.h kernel/proc.h kernel/glo.h kernel/type.h h/type.h
	$(AVR_CC) $(AVR_CFLAGS) $(AVR_INCLUDES) -c -o $@ $<

avr-boot: kernel/minix-avr.elf

avr-image: kernel/minix-avr.hex

avr-run: kernel/minix-avr-qemu.elf
	qemu-system-avr -machine arduino-uno -bios $< -monitor none -serial stdio

kernel/main-avr.o: kernel/main.c kernel/const.h kernel/proc.h kernel/glo.h kernel/type.h h/type.h
	$(AVR_CC) $(AVR_CFLAGS) -DF_CPU=16000000UL $(AVR_INCLUDES) -c -o $@ $<

kernel/mpxavr-avr.o: kernel/mpxavr.S
	$(AVR_CC) -mmcu=$(AVR_MCU) -Iinclude -Ih -Ikernel -x assembler-with-cpp -c -o $@ $<

kernel/minix-avr.elf: kernel/main-avr.o kernel/proc-avr.o kernel/system-avr.o kernel/clock-avr.o kernel/tty-avr.o kernel/vfs-avr.o kernel/flashfs-avr.o kernel/busybox-avr.o kernel/table-avr.o kernel/mpxavr-avr.o kernel/avr-layout.ld
	$(AVR_CC) -mmcu=$(AVR_MCU) -Wl,--gc-sections,-T,kernel/avr-layout.ld -o $@ $(filter %.o,$^)

kernel/minix-avr-qemu.elf: kernel/main-avr.o kernel/proc-avr.o kernel/system-avr.o kernel/clock-avr.o kernel/tty-avr.o kernel/vfs-avr.o kernel/flashfs-qemu-avr.o kernel/busybox-avr.o kernel/table-avr.o kernel/mpxavr-avr.o kernel/avr-layout.ld
	$(AVR_CC) -mmcu=$(AVR_MCU) -Wl,--gc-sections,-T,kernel/avr-layout.ld -o $@ $(filter %.o,$^)

kernel/minix-avr.hex: kernel/minix-avr.elf
	$(AVR_OBJCOPY) -O ihex -R .eeprom $< $@

# --- Clean ---
clean:
	rm -f $(LIB_DIR)/*.o $(LIBC)
	rm -f $(KERNEL_DIR)/*.o $(KERNEL_BIN)
	rm -f $(KERNEL_DIR)/*-avr.o
	rm -f $(KERNEL_DIR)/minix-avr.elf $(KERNEL_DIR)/minix-avr-qemu.elf $(KERNEL_DIR)/minix-avr.hex
	rm -f $(MM_DIR)/*.o $(MM_BIN)
	rm -f $(FS_DIR)/*.o $(FS_BIN)
	rm -f $(TOOLS_DIR)/*.o $(TOOLS_DIR)/bootblok.out $(INIT_BIN) $(FSCK_BIN) $(BOOTBLOK_BIN) $(BUILD_BIN) $(MKFS_BIN)
	rm -f $(IMAGE)
