# Hermes Microkernel

A freestanding x86_64 microkernel written in C and NASM assembly. Boots via GRUB2 using the Multiboot2 protocol, enters 64-bit long mode, and renders directly to a linear framebuffer.

## Features

- Multiboot2 compliant bootstrap
- x86_64 long mode with identity-mapped first 2MB
- Linear framebuffer rendering (1024x768x32)
- Pixel and rectangle drawing primitives
- In-kernel driver registry (64 driver capacity)
- Message-passing IPC with ring buffer and payload pool

## Project Structure

```
Hermes/
├── boot.asm          # Multiboot2 bootstrap, long mode entry
├── main.c            # Kernel entry point, framebuffer driver
├── hermes_pkg.c      # Driver registry and IPC subsystem
├── hermes.h          # Types, structs, and function declarations
└── linker.ld         # GNU LD linker script
```

## Requirements

- NASM
- GCC (x86_64, freestanding)
- GNU Binutils (ld)
- GRUB2 (grub-pc-bin, grub-common, xorriso)
- QEMU (qemu-system-x86_64)

On Ubuntu/Debian/WSL:
```bash
sudo apt install nasm gcc binutils grub-pc-bin grub-common xorriso qemu-system-x86
```

## Building

```bash
nasm -f elf64 boot.asm -o boot.o
gcc -m64 -ffreestanding -fno-stack-protector -nostdlib -c main.c -o main.o
gcc -m64 -ffreestanding -fno-stack-protector -nostdlib -c hermes_pkg.c -o pkg.o
ld -n -T linker.ld boot.o main.o pkg.o -o hermes.elf
```

## Creating a Bootable ISO

```bash
mkdir -p iso/boot/grub
cp hermes.elf iso/boot/
cat > iso/boot/grub/grub.cfg << 'EOF'
menuentry "Hermes" {
    insmod all_video
    set gfxmode=1024x768x32
    set gfxpayload=keep
    multiboot2 /boot/hermes.elf
    boot
}
EOF
grub-mkrescue -o hermes.iso iso/
```

## Running

```bash
qemu-system-x86_64 -cdrom hermes.iso -m 256M
```

On Windows with QEMU installed:
```powershell
& "C:\Program Files\qemu\qemu-system-x86_64.exe" -cdrom E:\Hermes\hermes.iso -m 256M
```

## Architecture

### Boot sequence
1. GRUB loads `hermes.elf` and passes control to `start` in `boot.asm`
2. CPUID checks confirm long mode availability
3. PML4, PDPT, and PD page tables are built to identity-map the first 2MB
4. PAE is enabled, EFER.LME is set, paging is activated
5. A far jump loads the 64-bit code segment and enters long mode
6. A 16KB kernel stack is set up and `hermes_main` is called

### Memory layout
| Region | Address |
|---|---|
| Kernel load base | 0x100000 (1MB) |
| Kernel stack | 16KB in BSS |
| IPC payload pool | 4MB in BSS |
| Framebuffer | Provided by GRUB/BIOS |

### Driver Registry
Drivers are registered via `sys_register_driver()` which accepts a `struct driver_object` containing PCI vendor/device IDs, a base address, IRQ line, and an init callback. The registry holds up to 64 drivers.

### IPC
`hermes_ipc_send()` copies a message payload into a 4MB kernel-managed pool and enqueues a descriptor in a 256-slot ring buffer. `hermes_ipc_recv()` dequeues messages by target PID.

## Status

Work in progress. Currently boots to a framebuffer splash screen. Next steps:
- IDT and interrupt handling
- Keyboard driver
- Memory allocator
- Basic shell

## License

MIT
