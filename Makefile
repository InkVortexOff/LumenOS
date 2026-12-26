CC      := gcc
LD      := ld
NASM    := nasm
PYTHON  := python3
QEMU    := qemu-system-x86_64

CFLAGS  := -ffreestanding -fno-pic -fno-pie -mcmodel=small -mno-red-zone \
           -mno-sse -mno-sse2 -mno-mmx -mno-80387 -fno-stack-protector \
           -fno-asynchronous-unwind-tables -fno-unwind-tables \
           -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function \
           -nostdlib -Ikernel/include
LDFLAGS := -T kernel/linker.ld -nostdlib -z max-page-size=0x1000 -z noexecstack
ASFLAGS := -f elf64

BUILD   := build
OBJDIR  := $(BUILD)/obj
ISODIR  := $(BUILD)/iso
ISO     := $(BUILD)/LumenOS.iso

C_SRCS   := $(shell find kernel -name '*.c' | sort)
ASM_SRCS := $(shell find kernel -name '*.asm' | sort)
OBJS     := $(patsubst kernel/%.c,$(OBJDIR)/%.o,$(C_SRCS)) \
            $(patsubst kernel/%.asm,$(OBJDIR)/%.asm.o,$(ASM_SRCS))

.PHONY: all iso kernel font initrd run run-headless clean dirs

all: iso

dirs:
	@mkdir -p $(OBJDIR) $(ISODIR)/boot/grub

$(OBJDIR)/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/%.asm.o: kernel/%.asm
	@mkdir -p $(dir $@)
	$(NASM) $(ASFLAGS) $< -o $@

font:
	@if [ ! -f kernel/lib/font_data.c ] || [ tools/mkfont.py -nt kernel/lib/font_data.c ]; then $(PYTHON) tools/mkfont.py; fi
	@if [ ! -f kernel/ui/cursor_data.c ] || [ tools/mkcursor.py -nt kernel/ui/cursor_data.c ]; then $(PYTHON) tools/mkcursor.py; fi

initrd: font
	@mkdir -p $(BUILD)
	$(PYTHON) tools/mkinkfs.py rootfs $(BUILD)/inkfs.img

kernel: $(OBJS)
	@mkdir -p $(BUILD)
	$(LD) $(LDFLAGS) $(OBJS) -o $(BUILD)/lumenos.elf
	@echo "kernel size: $$(stat -c%s $(BUILD)/lumenos.elf) bytes"

iso: dirs initrd kernel
	cp $(BUILD)/lumenos.elf $(ISODIR)/boot/lumenos.elf
	cp $(BUILD)/inkfs.img $(ISODIR)/boot/inkfs.img
	cp $(BUILD)/inkfs.img $(ISODIR)/inkfs.img
	cp boot/grub.cfg $(ISODIR)/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) $(ISODIR) >/dev/null 2>&1
	cp $(ISO) LumenOS.iso
	@echo "ISO ready: $(ISO) ($$(stat -c%s $(ISO)) bytes)"

run: iso
	$(QEMU) -cdrom $(ISO) -m 256M -rtc base=localtime -no-reboot -no-shutdown \
		-serial file:$(BUILD)/serial.log

run-headless: iso
	$(QEMU) -cdrom $(ISO) -m 256M -rtc base=localtime -no-reboot \
		-serial file:$(BUILD)/serial.log -display none

clean:
	rm -rf $(BUILD)
