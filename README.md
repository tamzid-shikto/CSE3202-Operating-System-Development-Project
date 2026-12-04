# kacchiOS — CSE3202 Operating System Development Project

A minimal, 32-bit x86 (`i386`) bare-metal educational operating system written from scratch in C, GAS assembly, and NASM for the **CSE3202 Operating System Development** course.

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Architecture](https://img.shields.io/badge/Arch-x86%20(i386)-lightgrey.svg)]()
[![Emulator](https://img.shields.io/badge/QEMU-i386-orange.svg)]()

---

## Overview

`kacchiOS` is a freestanding, Multiboot-compliant kernel inspired by XINU OS. It boots directly into 32-bit protected mode under QEMU/GRUB and implements core OS subsystems: serial I/O, kernel memory allocation, process management, inter-process communication (IPC), hardware timer interrupts, preemptive priority scheduling with aging, and an interactive serial shell.

---

## Implemented Features

- **Multiboot Bootloader & Memory Layout** ([`boot.S`](boot.S), [`link.ld`](link.ld))
  - Multiboot v1 header (`0x1BADB002`), 16 KB bootstrap stack, and `.bss` zero-initialization.
  - Kernel linked at `1M` (`0x100000`) with a 4 KB-aligned `__kernel_end` symbol.
- **COM1 Serial Driver** ([`serial.c`](serial.c), [`serial.h`](serial.h), [`io.h`](io.h))
  - Polling-based character and string I/O over COM1 (`serial_init`, `serial_putc`, `serial_puts`, `serial_available`, `serial_getc`).
- **Kernel Memory Allocator** ([`memory.c`](memory.c), [`memory.h`](memory.h))
  - Heap allocation (`new_heap`) growing upward from 8-byte-aligned `__kernel_end`.
  - Per-process stack allocation (`new_stack`) growing downward from `MEM_END` (`0x04000000`, 64 MB).
- **Process Management & IPC** ([`process.c`](process.c), [`process.h`](process.h))
  - Fixed-size process table (`NPROC = 8`, including `NULLPROC = 0`) with states: `PR_STATE_FREE`, `PR_STATE_CURRENT`, `PR_STATE_READY`, `PR_STATE_RECV`, `PR_STATE_SLEEP`, `PR_STATE_SUSP`, and `PR_STATE_WAIT`.
  - Lifecycle and control APIs: `create_process`, `kill`, `exit_process`, `ready`, `suspend`, `resume`, `getpid`, `getprio`, `chprio`, `sleep_ticks`, and `userret` automatic cleanup on process return.
  - Per-process `1024`-byte (`IPC_SIZE`) message pipe via `ipc_send`, `ipc_msg_avail`, and `ipc_receive`.
- **Preemptive Priority Scheduler with Aging** ([`scheduler.c`](scheduler.c), [`scheduler.h`](scheduler.h), [`ctxsw.S`](ctxsw.S), [`timer.asm`](timer.asm))
  - Priority-ordered doubly linked ready queue (`1` to `MAXPRIO = 100`; null process at priority `0`).
  - Hardware timer interrupt via remapped PIC (`IRQ0` → vector `32`) and PIT channel 0 (`1193182 / 119 ≈ 10027 Hz`, ~`99.7 µs` per tick).
  - Configurable time quantum (`QUANTUM = 1`, `set_quantum`, `get_quantum`) and deferred rescheduling (`resched_cntl` with `DEFER_START` / `DEFER_STOP`).
  - Priority aging (`age_processes` every `AGE_INTERVAL = 25` ticks, incrementing waiting ready processes by `AGE_INCREMENT = 1` up to `MAXPRIO` and restoring `base_priority` upon preemption).
  - Register-level x86 context switching (`ctxsw`) saving/restoring `ebp`, `eflags`, and `pushal`/`popal` registers.
- **Interactive Serial Shell** ([`kernel.c`](kernel.c))
  - Runs as a dedicated `shell` process (priority `25`, 16 KB stack, 16 KB heap) with `> ` prompt and backspace support.

---

## Interactive Shell Commands

| Command | Description |
|---------|-------------|
| `ps` | Spawns a transient process to list all active processes (PID and name) |
| `counter_start` | Launches a background counter process (`counter_start`) |
| `counter_print` | Prints the current counter value (`Count: <value>`) |
| `counter_exit` | Terminates the background counter process |

---

## Getting Started

### Prerequisites

You need a 32-bit x86 toolchain (`gcc` with `-m32`, GNU `ld`, GNU `as`, `nasm`, `make`) and `qemu-system-i386`:

```bash
# Ubuntu / Debian
sudo apt-get update
sudo apt-get install build-essential gcc-multilib nasm qemu-system-x86

# Arch Linux
sudo pacman -S base-devel gcc-multilib nasm qemu-system-x86
```

### Build and Run

```bash
# Clone the repository
git clone https://github.com/tamzid-shikto/CSE3202-Operating-System-Development-Project.git
cd CSE3202-Operating-System-Development-Project

# Clean and build kernel.elf
make clean
make

# Run in QEMU (serial console in terminal)
make run
```

---

## Makefile Targets

| Target | Command | Description |
|--------|---------|-------------|
| Build | `make` or `make all` | Compiles and links `kernel.elf` |
| Run (Serial) | `make run` | Boots `kernel.elf` in `qemu-system-i386` with 64 MB RAM and serial stdio |
| Run (VGA + Serial) | `make run-vga` | Boots `kernel.elf` in QEMU with VGA display and serial console |
| Debug | `make debug` | Starts QEMU paused (`-s -S`) listening for GDB on `localhost:1234` |
| Clean | `make clean` | Removes `*.o`, `*.d`, and `kernel.elf` |

To attach GDB during `make debug`:

```bash
gdb -ex 'target remote localhost:1234' -ex 'symbol-file kernel.elf'
```

---

## Project Structure

```text
.
├── boot.S          # Multiboot header, bootstrap stack, BSS clear, kmain entry
├── ctxsw.S         # Low-level x86 context switch (ctxsw)
├── timer.asm       # PIC remapping, PIT configuration, IDT setup, IRQ0 handler
├── kernel.c        # Kernel entry point (kmain) and interactive serial shell
├── memory.c / .h   # Kernel heap and per-process stack allocator
├── process.c / .h  # Process table, ready queue, lifecycle, sleep, and IPC
├── scheduler.c/.h  # Preemptive priority scheduler, aging, and resched_cntl
├── serial.c / .h   # COM1 serial port driver
├── string.c / .h   # Minimal freestanding string helpers
├── io.h            # x86 port I/O inline assembly helpers (inb/outb)
├── types.h         # Fixed-width integer types and status macros (OK/SYSERR)
├── link.ld         # ELF32 i386 linker script (1M load address)
├── Makefile        # Build, QEMU run, and GDB debug targets
└── LICENSE         # MIT License
```

---

## License

This project is licensed under the MIT License — see [LICENSE](LICENSE) for details.
