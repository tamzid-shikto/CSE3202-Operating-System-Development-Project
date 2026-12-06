# kacchiOS — CSE3202 Operating System Development Project

A minimal, 32-bit x86 (`i386`) bare-metal educational operating system written from scratch in C, GAS assembly, and NASM for the **CSE3202 Operating System Development** course.

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Architecture](https://img.shields.io/badge/Arch-x86%20(i386)-lightgrey.svg)](#architecture--memory-layout)
[![Multiboot](https://img.shields.io/badge/Boot-Multiboot%20v1-success.svg)](#bootloader--memory-map)
[![Emulator](https://img.shields.io/badge/Emulator-QEMU%20i386-orange.svg)](#getting-started)

---

## Table of Contents

- [Overview](#overview)
- [Architecture & Memory Layout](#architecture--memory-layout)
- [Core Subsystems](#core-subsystems)
  - [Bootloader & Memory Map](#bootloader--memory-map)
  - [Kernel Memory Allocator](#kernel-memory-allocator)
  - [Process Management & IPC](#process-management--ipc)
  - [Preemptive Priority Scheduler & Aging](#preemptive-priority-scheduler--aging)
  - [Serial Console Driver & Utilities](#serial-console-driver--utilities)
- [Interactive Serial Shell & Commands](#interactive-serial-shell--commands)
- [Getting Started](#getting-started)
  - [Prerequisites](#prerequisites)
  - [Build and Run](#build-and-run)
  - [Makefile Targets](#makefile-targets)
  - [Debugging with GDB](#debugging-with-gdb)
- [Kernel API Summary](#kernel-api-summary)
- [Project Structure](#project-structure)
- [Design Notes & Limitations](#design-notes--limitations)
- [License](#license)

---

## Overview

`kacchiOS` is a freestanding, Multiboot-compliant monolithic kernel inspired by XINU. Booting directly into 32-bit protected mode under QEMU or a Multiboot-compatible loader, it implements the foundational components of an operating system without relying on the C standard library:

- **Multiboot v1 bootstrap & ELF32 linking** at `1 MiB` (`0x00100000`)
- **Dual-ended physical memory allocator** with best-fit reuse and block coalescing across 64 MiB of RAM
- **Process table (`NPROC = 8`)** with priority-ordered ready queue, sleep ticks, suspend/resume, and automatic exit cleanup
- **Per-process IPC message pipe** (`1024` bytes) for asynchronous string/byte passing
- **Hardware PIT/PIC timer interrupts** (~10 kHz tick rate) driving preemptive priority scheduling, time-quantum slicing, and starvation-preventing priority aging
- **COM1 serial console driver** powering an interactive command shell with 11 built-in applications

---

## Architecture & Memory Layout

### Boot & Execution Flow

1. **Multiboot Entry (`boot.S`)**: Sets up a 16 KiB bootstrap stack, zeros `.bss` (`__bss_start` to `__bss_end`), and jumps to `kmain()`.
2. **Kernel Initialization (`kernel.c`)**: Initializes the COM1 UART (`serial_init`), memory regions (`memory_init`), and process table with `NULLPROC` at PID `0` (`process_init`).
3. **Initial Processes**: Spawns the interactive `shell` process (priority `25`, 16 KiB stack/heap) and the background `counter_start` process (priority `100`, 1 KiB stack/heap).
4. **Scheduling Loop**: `scheduler_init()` remaps the 8259A PIC, configures PIT Channel 0, loads the IDT for `IRQ0`, and enables interrupts (`sti`). Calling `yield()` hands control to the highest-priority ready process while `kmain()` loops on `hlt` as `NULLPROC`.

### Physical Address Map (64 MiB)

```text
0x00000000  ┌───────────────────────────────────────────────┐
            │ BIOS / Real-Mode & Reserved Low Memory        │
0x00100000  ├───────────────────────────────────────────────┤ 1 MiB (link.ld)
            │ Kernel Image (.multiboot, .text, .rodata,     │
            │               .data, .bss + 16 KiB boot stack)│
__kernel_end├───────────────────────────────────────────────┤ 4 KiB-aligned
            │ Kernel & Process Heaps  (grows upward ↑)      │
            │   • Allocated via new_heap() / memory_alloc() │
            │   • 8-byte aligned, best-fit + coalescing     │
            │                                               │
            │          ... Unallocated RAM ...              │
            │                                               │
            │ Per-Process Stacks      (grows downward ↓)    │
            │   • Allocated via new_stack()                 │
0x04000000  └───────────────────────────────────────────────┘ 64 MiB (MEM_END)
```

---

## Core Subsystems

### Bootloader & Memory Map

Implemented in [`boot.S`](boot.S) and [`link.ld`](link.ld):

- **Multiboot v1 Header**: Magic `0x1BADB002`, flags `0x00000000`, and checksum `-(0x1BADB002 + 0x00000000)` placed in `.multiboot` at the start of `.text`.
- **Bootstrap Stack & BSS Clear**: Reserves a 16-byte-aligned 16,384-byte stack in `.bss` and clears `[__bss_start, __bss_end)` before invoking `kmain`.
- **Linker Script**: Outputs `elf32-i386` with entry point `start` at `1M` and exports a 4 KiB-aligned `__kernel_end` boundary.

### Kernel Memory Allocator

Implemented in [`memory.c`](memory.c) and [`memory.h`](memory.h):

- **Managed Region**: Spans from 8-byte-aligned `__kernel_end` up to `MEM_END` (`0x04000000`, 64 MiB).
- **Dual-Growth Allocation**:
  - `new_heap(size)` / `memory_alloc(size)` allocates upward from `heap_free_addr`.
  - `new_stack(size)` allocates downward from `stack_free_addr`, returning the top-of-stack address (`addr + size - 4`) suitable for descending x86 stacks.
- **Free Lists, Best-Fit & Coalescing**:
  - Separate sorted free-block arrays (`heap_free` and `stack_free`, up to `MAX_BLOCKS = 64` entries each).
  - All allocation sizes are rounded up to 8-byte boundaries (`align8`).
  - `find_best_fit()` selects the smallest free block satisfying a request before bumping the frontier pointers.
  - `free_heap()` / `free_stack()` / `memory_free()` merge contiguous freed blocks (`add_free_block`) and reclaim memory directly adjacent to `heap_free_addr` or `stack_free_addr`.
- **Concurrency & Telemetry**: All allocator operations run inside `irq_save()` / `irq_restore()` critical sections and guard against heap/stack collision. Live statistics are exposed via `get_total_memory()`, `get_free_memory()`, and `get_allocated_memory()`.

### Process Management & IPC

Implemented in [`process.c`](process.c) and [`process.h`](process.h):

- **Process Table**: Fixed capacity `NPROC = 8` (PIDs `0`–`7`). `PID 0` is reserved for `NULLPROC` (`"null"`, priority `0`).
- **Process States**:
  - `PR_STATE_FREE` (`0`), `PR_STATE_CURRENT` (`1`), `PR_STATE_READY` (`2`), `PR_STATE_RECV` (`3`), `PR_STATE_SLEEP` (`4`), `PR_STATE_SUSP` (`5`), `PR_STATE_WAIT` (`6`).
- **Priority Ready Queue**:
  - Doubly linked list bounded by `ready_queue_head` (`key = 0x7FFFFFFF`) and `ready_queue_tail` (`key = -1`) using a static pool of `queue_nodes[NPROC]`.
  - Maintained in descending priority order (`1` to `MAXPRIO = 100`, FIFO among equal priorities).
- **Process Creation (`create_process`)**:
  - Allocates a dedicated stack (`new_stack`), heap (`new_heap`), and `1024`-byte (`IPC_SIZE`) message pipe (`new_heap(IPC_SIZE)`).
  - Copies any non-null `arg` string into the child's own heap so caller buffers (such as the shell input line) can be safely reused.
  - Pre-populates the stack frame with `arg`, the `userret` cleanup trampoline (calls `kill(getpid())` if a process returns), entry point `func`, initial `ebp` (`0`), `eflags` (`0x202` with `IF=1`), and zeroed `pushal` registers.
- **Inter-Process Communication (IPC)**:
  - Each PCB holds a `1024`-byte `ipc_pipe` buffer and an `ipc_message_avail` flag.
  - `ipc_send(pid, msg, len)` copies `1..1024` bytes into the receiver's pipe (returns `SYSERR` if an unread message is already pending).
  - `ipc_msg_avail()` polls message availability; `ipc_receive()` returns the buffer pointer and clears the availability flag.

### Preemptive Priority Scheduler & Aging

Implemented in [`scheduler.c`](scheduler.c), [`scheduler.h`](scheduler.h), [`ctxsw.S`](ctxsw.S), and [`timer.asm`](timer.asm):

- **Interrupt Controller & Timer (`timer.asm`)**:
  - Remaps the dual 8259A PIC (`IRQ0–7` → vectors `32–39`, `IRQ8–15` → vectors `40–47`) and masks all lines except `IRQ0`.
  - Programs PIT Channel 0 in Mode 2 (rate generator) with divisor `119`: `1193182 / 119 ≈ 10027 Hz` (~`99.7 µs` per tick).
  - Installs a 32-bit interrupt gate (`0x8E`) at IDT vector `32` (`irq0`), which sends PIC EOI (`0x20`) *before* calling `timer_tick()` so preemption can switch away safely.
- **Time-Sliced Preemption & Sleep Wakeups**:
  - Default time quantum is `QUANTUM = 1000` ticks (~100 ms at ~10 kHz), adjustable at runtime via `set_quantum()` / `get_quantum()`.
  - Each `timer_tick()` decrements `sleep_ticks` for `PR_STATE_SLEEP` processes and moves expired ones back to `PR_STATE_READY`, triggering `resched()` when `preempt` reaches `0` or a sleeper wakes.
  - Equal-priority ready processes preempt round-robin (`ptold->priority > ready_first_priority()` is required to stay current without yielding).
- **Priority Aging**:
  - Every `AGE_INTERVAL = 25` ticks, `age_processes()` increments `wait_ticks` and boosts the dynamic `priority` of waiting `PR_STATE_READY` processes (excluding `NULLPROC`) by `AGE_INCREMENT = 1` up to `MAXPRIO` (`100`), preventing starvation.
  - When a running process is preempted back to the ready queue, its `priority` resets to `base_priority`.
- **Deferred Rescheduling & Context Switch**:
  - `resched_cntl(DEFER_START / DEFER_STOP)` supports nested preemption deferral (`Defer.ndefers` / `Defer.attempt`).
  - `ctxsw(char **old_sp, char **new_sp)` in [`ctxsw.S`](ctxsw.S) saves `ebp`, `eflags`, and `pushal` registers, swaps `%esp`, and restores the target process context.

### Serial Console Driver & Utilities

Implemented in [`serial.c`](serial.c), [`serial.h`](serial.h), [`io.h`](io.h), [`string.c`](string.c), [`string.h`](string.h), [`utils.c`](utils.c), [`utils.h`](utils.h), and [`types.h`](types.h):

- **COM1 UART Driver**: Polling 16550 serial driver at port `0x3F8` configured for `38400` baud, `8N1`, and 14-byte FIFO enabled (`0xC7`). Automatically translates `\n` to `\r\n` on output.
- **Port I/O**: Inline assembly `inb()` and `outb()` helpers in [`io.h`](io.h).
- **Freestanding Helpers**: `strlen`, `strcmp`, `strcpy`, `str` (signed integer formatting), `argv` (whitespace token extraction up to 31 characters), and `parseint`.

---

## Interactive Serial Shell & Commands

The `shell_process` in [`kernel.c`](kernel.c) runs at priority `25` with a `16 KiB` stack and `16 KiB` heap. It prompts with `> `, reads up to `127` printable ASCII characters (`MAX_INPUT = 128`) with backspace (`\b` / `0x7F`) editing, and calls `yield()` while waiting for serial input. Every command spawns a process via `run_app()` with a `1024`-byte stack, `1024`-byte heap, and priority `100`.

> **Note:** On boot, `kmain()` automatically launches `counter_start` alongside `shell`.

| Command | Arguments | Description |
|---------|-----------|-------------|
| `ps` | — | Lists all active (non-free) processes with their PID and name |
| `kill` | `<pid>` | Terminates the process with the specified PID |
| `echo` | `<word>` | Prints the first whitespace-delimited argument token (`argv(cmd, 1)`) |
| `memory_stat` | — | Displays `Free`, `Used`, and `Total` kernel memory in KiB |
| `quantum status` | — | Displays the current scheduler time quantum (in ticks) |
| `quantum change` | `<value>` | Updates the scheduler time quantum via `set_quantum()` |
| `live_counter` | `<start>` | Counts down from `<start>` to `0` on the serial console, then exits |
| `receiver_bg` | — | Starts a background IPC listener printing incoming messages |
| `sender` | `<message>` | Sends the first token (`argv(cmd, 1)`) to `receiver_bg` via `ipc_send()` |
| `counter_start` | — | Starts (or restarts) the background counter loop |
| `counter_print` | — | Prints the current background counter value (`Count: <value>`) |
| `counter_exit` | — | Kills the running background counter process |

### Usage Examples

```text
> ps                              # List active processes (null, shell, counter_start, ...)
> memory_stat                     # Inspect free, used, and total RAM in KiB
> quantum status                  # Check current scheduler time quantum
> quantum change 500              # Change time quantum to 500 ticks
> live_counter 5                  # Count down from 5 to 0
> receiver_bg                     # Start background IPC receiver
> sender hello                    # Send "hello" to receiver_bg
> counter_print                   # Print current background counter value
> counter_exit                    # Stop the background counter process
> kill 3                          # Terminate process with PID 3
```

---

## Getting Started

### Prerequisites

Building and running `kacchiOS` requires a 32-bit x86 (`i386`) C toolchain, `nasm`, `make`, and `qemu-system-i386`:

```bash
# Ubuntu / Debian
sudo apt-get update
sudo apt-get install build-essential gcc-multilib nasm qemu-system-x86 gdb

# Arch Linux
sudo pacman -S base-devel gcc-multilib nasm qemu-system-x86 gdb
```

### Build and Run

```bash
# Clone the repository
git clone https://github.com/tamzid-shikto/CSE3202-Operating-System-Development-Project.git
cd CSE3202-Operating-System-Development-Project

# Clean previous artifacts and build kernel.elf
make clean
make

# Boot in QEMU with serial console attached to stdio
make run
```

To exit QEMU when running with `-display none -serial stdio`, press `Ctrl+A` followed by `X`.

### Makefile Targets

| Target | Command | Description |
|--------|---------|-------------|
| Build | `make` / `make all` | Compiles C, GAS (`.S`), and NASM (`.asm`) sources and links `kernel.elf` |
| Run (Serial) | `make run` | Runs `qemu-system-i386 -kernel kernel.elf -m 64M -serial stdio -display none` |
| Run (VGA + Serial) | `make run-vga` | Runs QEMU with a VGA window and multiplexed serial monitor (`-serial mon:stdio`) |
| Debug | `make debug` | Starts QEMU paused (`-s -S`) waiting for GDB on port `1234` |
| Clean | `make clean` | Deletes `*.o`, `*.d`, and `kernel.elf` |

**Compiler & Linker Flags:**
- `CFLAGS`: `-m32 -ffreestanding -O2 -Wall -Wextra -nostdinc -fno-builtin -fno-stack-protector -I. -MMD`
- `ASFLAGS`: `--32`
- `NASM`: `-f elf32`
- `LDFLAGS`: `-m elf_i386 -T link.ld`

### Debugging with GDB

Start QEMU in paused debug mode:

```bash
make debug
```

In a second terminal, attach GDB and load kernel symbols:

```bash
gdb -ex 'target remote localhost:1234' -ex 'symbol-file kernel.elf'
```

---

## Kernel API Summary

| Header | Key Functions / Macros | Purpose |
|--------|------------------------|---------|
| [`memory.h`](memory.h) | `memory_init`, `new_heap`, `new_stack`, `free_heap`, `free_stack`, `memory_alloc`, `memory_free` | Dual-ended best-fit memory allocation and coalescing free-block management (`memory.c` also provides `get_total_memory`, `get_free_memory`, `get_allocated_memory`) |
| [`process.h`](process.h) | `process_init`, `create_process`, `kill`, `exit_process`, `ready`, `suspend`, `resume`, `getpid`, `getprio`, `chprio`, `sleep_ticks`, `userret` | Process lifecycle, priority queue management, sleep/suspend states |
| [`process.h`](process.h) | `ipc_send`, `ipc_msg_avail`, `ipc_receive` | `1024`-byte single-slot per-process message pipe |
| [`scheduler.h`](scheduler.h) | `scheduler_init`, `timer_init`, `timer_tick`, `resched`, `resched_cntl`, `yield`, `set_quantum`, `get_quantum`, `age_processes`, `ctxsw`, `irq_save`, `irq_restore` | Preemptive priority scheduling, aging, time-quantum control, and IRQ guards |
| [`serial.h`](serial.h) | `serial_init`, `serial_putc`, `serial_puts`, `serial_available`, `serial_getc` | Polling COM1 (`0x3F8`) UART character and string I/O |
| [`string.h`](string.h) / [`utils.h`](utils.h) | `strlen`, `strcmp`, `strcpy`, `str`, `argv`, `parseint` | Freestanding string and integer parsing utilities |

---

## Project Structure

```text
.
├── boot.S          # Multiboot v1 header, 16 KiB bootstrap stack, .bss clear, kmain entry
├── ctxsw.S         # Low-level x86 context switch (ctxsw)
├── timer.asm       # 8259A PIC remapping, PIT Ch0 setup, IDT entry 32, IRQ0 stub
├── kernel.c        # Kernel entry point (kmain) and interactive serial shell
├── apps.c / .h     # Built-in shell applications (ps, kill, echo, memory_stat, IPC, counters, quantum)
├── memory.c / .h   # Heap & stack allocator with best-fit reuse, coalescing, and memory stats
├── process.c / .h  # Process table, priority ready queue, lifecycle APIs, sleep, and IPC pipe
├── scheduler.c/.h  # Preemptive priority scheduler, aging, quantum control, and resched_cntl
├── serial.c / .h   # COM1 (0x3F8) 16550 UART serial driver
├── string.c / .h   # Freestanding string, integer formatting (str), and tokenization (argv)
├── utils.c / .h    # Integer parsing utility (parseint)
├── io.h            # x86 inline assembly I/O port helpers (inb, outb)
├── types.h         # Fixed-width integer types and status constants (OK, SYSERR, TRUE, FALSE)
├── link.ld         # ELF32 i386 linker script (1 MiB load address, __kernel_end symbol)
├── Makefile        # Build, QEMU run, and GDB debug targets
├── LICENSE         # MIT License
└── README.md       # Project documentation
```

---

## Design Notes & Limitations

- **Fixed Process Limit (`NPROC = 8`)**: Up to 7 user/kernel processes can coexist alongside `NULLPROC` (`PID 0`). Because `kmain` starts both `shell` and `counter_start`, 5 slots remain available for additional commands (`ps`, `receiver_bg`, etc.).
- **Process Reclamation**: `kill()` marks the PCB slot `PR_STATE_FREE` and removes it from the ready queue, though it does not automatically invoke `free_heap()` / `free_stack()` on the terminated process's stack, heap, or `ipc_pipe` allocations.
- **Command Tokenization**: `argv(cmd, index)` returns a static 32-byte buffer containing a single space-delimited token (max 31 characters). Consequently, `echo` and `sender` currently operate on a single token (`argv(cmd, 1)`), and `str()` shares a static 12-byte buffer.
- **Single-Slot IPC**: Each process has one `1024`-byte `ipc_pipe` slot; `ipc_send()` returns `SYSERR` if a previous message has not yet been read via `ipc_receive()`.
- **Prebuilt Artifacts in Repository**: Prebuilt object files (`*.o`), dependency files (`*.d`), `kernel.elf`, and a project snapshot archive (`CSE3202-Operating-System-Development-Project.zip`) are present in the repository; run `make clean && make` after modifying source files to ensure a fresh build.

---

## License

This project is licensed under the MIT License — see the [LICENSE](LICENSE) file for details.
