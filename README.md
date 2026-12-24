# SlopOS

```text
   _____
  / ____|             SlopOS
 | (___                A small experimental 32-bit operating system
  \___ \
  ____) |
 |_____/
```

SlopOS is an experiment in seeing how far free AI models can get when asked to write a complete operating system. I let AI write all of the code. The project began with Claude-Code connected to Groq through FreeLLMAPI, with some help from Grok. I later switched to Codex. I used free models throughout and paid exactly **€0 in token costs**.

This is a learning and exploration project, not an attempt to build a practical desktop or server OS. It currently targets the BIOS-based 32-bit x86 PC. It has been run with `qemu-system-i386` and DOSBox; real 386 hardware may work, but I have not tested it because I do not own a 386.

## What it can do

- Boot from a 1.44 MiB floppy image and start a small freestanding C kernel.
- Run flat 32-bit programs through a software interrupt syscall interface.
- Provide an interactive shell (`slopsh`) with working-directory navigation, file and directory commands, variables, simple scripts, and external commands.
- Read and write files on its small custom filesystem. Runtime changes are written back to the floppy image and persist across boots.
- Edit small text files with `sloptxt` (up to 4096 bytes).
- Run `fetch` to show the SlopOS logo, kernel name, heap use, and floppy use.
- Run `brainfuck` to interpret Brainfuck source files.
- Start SlopDex, a graphical 320x200 desktop with a mouse driven Start menu and live CMOS clock/date.
- Launch windowed terminal, paint, file manager, text editor, and games from `/apps`.
- Run real `slopsh` inside the graphical terminal, with VTY scrollback and app commands resolved from `/apps` as well as `/bin`. Bundled executables each have a separate load slot, including `fetch` and `brainfuck`.
- Offer a 320×200, 256-color framebuffer mode and an 80×25 text mode, keyboard input, a heap, and cooperative process execution.

The shell commands include `help`, `cd`, `ls`, `cat`, `cp`, `mkdir`, `rm` (including `rm -r`), `touch`, `pwd`, `free`, `clear`, `echo`, `set`, `read`, `fetch`, `if`/`else`/`fi`, `reboot`, `shutdown`, and `exit`. Scripts support variable expansion and simple conditions.

The filesystem and machine are deliberately small: the filesystem preloads up to 832 sectors (416 KiB) from the floppy, the image is a 1.44 MiB floppy, the directory table holds 56 entries, and executable flat binaries are limited to 64 KiB. SlopDex supports PS/2 mouse input and provides a small graphics SDK for draggable app windows. The example Brainfuck and SlopSh files are installed in the filesystem at `/examples`. Processes are cooperative, share one address space, and have no protection or preemption. Treat this as experimental software and keep a copy of any floppy image whose contents matter.

## Requirements

To build from source, install:

- GNU Make
- NASM
- Python 3
- An `i386-elf` cross toolchain providing `i386-elf-gcc`, `i386-elf-ld`, and `i386-elf-objcopy`

To run, use either:

- QEMU with the `qemu-system-i386` command (the Makefile's `run` target uses this), or
- DOSBox with BIOS floppy-image boot support. DOSBox variants differ in their boot commands; consult the documentation for the one you use.

The default QEMU configuration provides 32 MiB RAM. The kernel's managed heap occupies 16 MiB and the documented minimum is 22 MiB RAM.

### Installing build tools

On Debian or Ubuntu, NASM, Make, and Python are available from the system packages. The `i386-elf` cross compiler may need to be installed separately or built with a cross-toolchain package; a native `gcc -m32` is not a drop-in replacement for the Makefile's `i386-elf-*` commands.

On macOS with Homebrew, install `make`, `nasm`, and `python`, then install or build an `i386-elf` cross toolchain and ensure its binaries are on `PATH`. QEMU can be installed with `brew install qemu`.

## Build and run

From the project directory:

```sh
make
make run
```

This creates `SlopOS-floppy.img` and starts it in QEMU. To change QEMU memory, for example:

```sh
make run RAM_MB=64
```

`make clean` removes generated object files and images. The floppy image is also the writable filesystem: changes made while running persist in that image. Rebuilding the image from the seed filesystem replaces those runtime changes.

## Project layout

```text
mbr/       BIOS floppy boot sector
kernel/    32-bit kernel, BIOS helpers, syscall interface, linker script
init/      Initial user program and startup shell script
shell/     SlopSh command interpreter
textedit/  SlopTxt text editor
desktop/  SlopDex graphical desktop server
apps/     Bundled app sources and link scripts
examples/ Build-time background and HelloWorld source files (HelloWorld files are installed in /examples)
fetch/     System information and ASCII logo utility
brainfuck/ Brainfuck interpreter
create_fs.py  Builds the initial filesystem image
Makefile      Build, image creation, QEMU run, and clean targets
```

## Scope

SlopOS is useful as a compact place to explore booting, BIOS services, VGA output, syscalls, simple memory management, cooperative tasks, a tiny filesystem, and user-space tools. You could use it to inspect or edit small files in the emulator, run shell scripts, or experiment with programs built for its syscall interface. Its severe limits and lack of process isolation mean it is not intended for everyday computing or important data.
