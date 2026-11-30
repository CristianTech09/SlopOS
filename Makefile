# SlopOS floppy build (macOS and Linux)

CC      = i386-elf-gcc
LD      = i386-elf-ld
OBJCOPY = i386-elf-objcopy
NASM    = nasm
PYTHON  = python3

CFLAGS = -ffreestanding -m32 -O2 \
	-fno-pie -fno-pic -fno-stack-protector \
	-nostdlib -Wall -Wextra -I kernel -DMAX_PROCESSES=$(MAX_PROCESSES)

FLOPPY_SIZE    = 1474560
SECTOR_SIZE    = 512
BOOT_SECTORS   = 32
MAX_KERNEL_SIZE = $(shell expr $(BOOT_SECTORS) \* $(SECTOR_SIZE))
FS_START_LBA   = 33
FS_MAX_SECTORS = 36
RAM_MB         ?= 32
MAX_PROCESSES  = 128

.PHONY: all clean run

# init runs /initsv scripts; returning from init asks the kernel to shut down.

all: SlopOS-floppy.img

mbr/bootsect.bin: mbr/sector.asm
	$(NASM) -f bin -o $@ $<

kernel/boot.o: kernel/boot.asm
	$(NASM) -f elf32 -o $@ $<

# Firmware BIOS thunks implement persistent floppy writes and reversible video modes.
kernel/firmware.o: kernel/firmware.asm
	$(NASM) -f elf32 -o $@ $<

kernel/kernel.o: kernel/kernel.c kernel/syscall.h
	$(CC) $(CFLAGS) -c -o $@ $<

kernel/kernel.elf: kernel/boot.o kernel/firmware.o kernel/kernel.o kernel/linker.ld
	$(LD) -m elf_i386 -T kernel/linker.ld -o $@ kernel/boot.o kernel/firmware.o kernel/kernel.o

kernel/kernel.bin: kernel/kernel.elf
	$(OBJCOPY) -O binary $< $@

# The linker keeps .text.start first because flat binaries enter at their load address.
# init runs scripts in /initsv; slopsh supports path-based execution and forwards argv.
init/init.o: init/init.c kernel/syscall.h
	$(CC) $(CFLAGS) -c -o $@ $<

init/init.elf: init/init.o init/linker.ld
	$(LD) -m elf_i386 -T init/linker.ld -o $@ init/init.o

init/init.bin: init/init.elf
	$(OBJCOPY) -O binary $< $@

shell/shell.o: shell/shell.c kernel/syscall.h
	$(CC) $(CFLAGS) -c -o $@ $<

shell/shell.elf: shell/shell.o shell/linker.ld
	$(LD) -m elf_i386 -T shell/linker.ld -o $@ shell/shell.o

shell/slopsh.bin: shell/shell.elf
	$(OBJCOPY) -O binary $< $@

textedit/sloptxt.o: textedit/sloptxt.c kernel/syscall.h
	$(CC) $(CFLAGS) -c -o $@ $<

textedit/sloptxt.elf: textedit/sloptxt.o textedit/sloptxt.ld
	$(LD) -m elf_i386 -T textedit/sloptxt.ld -o $@ textedit/sloptxt.o

textedit/sloptxt.bin: textedit/sloptxt.elf
	$(OBJCOPY) -O binary $< $@

fetch/fetch.o: fetch/fetch.c kernel/syscall.h
	$(CC) $(CFLAGS) -c -o $@ $<

fetch/fetch.elf: fetch/fetch.o fetch/fetch.ld
	$(LD) -m elf_i386 -T fetch/fetch.ld -o $@ fetch/fetch.o

fetch/fetch.bin: fetch/fetch.elf
	$(OBJCOPY) -O binary $< $@

brainfuck/brainfuck.o: brainfuck/brainfuck.c kernel/syscall.h
	$(CC) $(CFLAGS) -c -o $@ $<

brainfuck/brainfuck.elf: brainfuck/brainfuck.o brainfuck/brainfuck.ld
	$(LD) -m elf_i386 -T brainfuck/brainfuck.ld -o $@ brainfuck/brainfuck.o

brainfuck/brainfuck.bin: brainfuck/brainfuck.elf
	$(OBJCOPY) -O binary $< $@

fs.img: init/init.bin shell/slopsh.bin textedit/sloptxt.bin fetch/fetch.bin brainfuck/brainfuck.bin init/scripts/slopsh create_fs.py
	$(PYTHON) create_fs.py $@ --dir /bin --dir /initsv --file /init=init/init.bin --file /bin/slopsh=shell/slopsh.bin --file /bin/sloptxt=textedit/sloptxt.bin --file /bin/fetch=fetch/fetch.bin --file /bin/brainfuck=brainfuck/brainfuck.bin --file /initsv/slopsh=init/scripts/slopsh

# Regeneration creates a fresh image from fs.img; runtime writes persist in the
# floppy image across boots until that image target must be rebuilt.
SlopOS-floppy.img: mbr/bootsect.bin kernel/kernel.bin fs.img
	@set -eu; \
	boot_size=$$(wc -c < mbr/bootsect.bin | tr -d ' '); \
	kernel_size=$$(wc -c < kernel/kernel.bin | tr -d ' '); \
	fs_size=$$(wc -c < fs.img | tr -d ' '); \
	if [ "$$boot_size" -ne $(SECTOR_SIZE) ]; then \
		echo "ERROR: Boot sector must be $(SECTOR_SIZE) bytes (got $$boot_size)"; exit 1; \
	fi; \
	if [ "$$kernel_size" -gt $(MAX_KERNEL_SIZE) ]; then \
		echo "ERROR: Kernel exceeds the $(BOOT_SECTORS)-sector limit ($$kernel_size bytes)"; exit 1; \
	fi; \
	if [ "$$fs_size" -gt $$(($(FS_MAX_SECTORS) * $(SECTOR_SIZE))) ]; then \
		echo "ERROR: Filesystem exceeds the $(FS_MAX_SECTORS)-sector preload limit ($$fs_size bytes)"; exit 1; \
	fi; \
	dd if=/dev/zero of=$@ bs=$(FLOPPY_SIZE) count=1 2>/dev/null; \
	dd if=mbr/bootsect.bin of=$@ conv=notrunc 2>/dev/null; \
	dd if=kernel/kernel.bin of=$@ bs=1 seek=$(SECTOR_SIZE) conv=notrunc 2>/dev/null; \
	dd if=fs.img of=$@ bs=1 seek=$$(($(FS_START_LBA) * $(SECTOR_SIZE))) conv=notrunc 2>/dev/null; \
	echo "Kernel: $$kernel_size bytes; filesystem: $$fs_size bytes at LBA $(FS_START_LBA)"; \
	echo "SlopOS-floppy.img created successfully"

run: SlopOS-floppy.img
	qemu-system-i386 -m $(RAM_MB)M -drive file=SlopOS-floppy.img,format=raw,if=floppy

clean:
	rm -f mbr/bootsect.bin kernel/boot.o kernel/firmware.o kernel/kernel.o \
		kernel/kernel.elf kernel/kernel.bin init/init.o init/init.elf \
		init/init.bin shell/shell.o shell/shell.elf shell/slopsh.bin \
		textedit/sloptxt.o textedit/sloptxt.elf textedit/sloptxt.bin \
		fetch/fetch.o fetch/fetch.elf fetch/fetch.bin \
		brainfuck/brainfuck.o brainfuck/brainfuck.elf brainfuck/brainfuck.bin \
		fs.img SlopOS-floppy.img
