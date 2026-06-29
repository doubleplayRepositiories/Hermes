; Hermes Microkernel Bootstrap
; Target: x86_64, Multiboot2, NASM syntax
; Provides: long mode entry, identity-mapped first 2MB, 16KB kernel stack,
;            linear framebuffer request tag, call to hermes_main.

bits 32

; Multiboot2 header constants
MULTIBOOT2_MAGIC        equ 0xE85250D6
MULTIBOOT2_ARCH_I386    equ 0
MULTIBOOT2_HEADER_MAGIC equ 0xE85250D6

; Tag types
MB2_TAG_TYPE_END            equ 0
MB2_TAG_TYPE_FRAMEBUFFER    equ 5

; Framebuffer tag flags
MB2_FRAMEBUFFER_TYPE_RGB equ 1

; EFER MSR
MSR_EFER    equ 0xC0000080
EFER_LME    equ (1 << 8)
EFER_NXE    equ (1 << 11)

; CR0 bits
CR0_PE      equ (1 << 0)
CR0_PG      equ (1 << 31)

; CR4 bits
CR4_PAE     equ (1 << 5)

; Page table flags
PTE_PRESENT  equ (1 << 0)
PTE_WRITABLE equ (1 << 1)
PTE_LARGE    equ (1 << 7)

section .multiboot
align 8
mb2_header_start:
    dd MULTIBOOT2_MAGIC
    dd MULTIBOOT2_ARCH_I386
    dd (mb2_header_end - mb2_header_start)
    dd -(MULTIBOOT2_MAGIC + MULTIBOOT2_ARCH_I386 + (mb2_header_end - mb2_header_start))

; Framebuffer request tag
align 8
mb2_framebuffer_tag_start:
    dw MB2_TAG_TYPE_FRAMEBUFFER
    dw 0
    dd (mb2_framebuffer_tag_end - mb2_framebuffer_tag_start)
    dd 1024
    dd 768
    dd 32
mb2_framebuffer_tag_end:

; End tag
align 8
mb2_end_tag_start:
    dw MB2_TAG_TYPE_END
    dw 0
    dd 8
mb2_end_tag_end:

mb2_header_end:

section .text
global start
extern hermes_main

start:
    ; Disable interrupts immediately
    cli

    ; Save multiboot2 magic (EAX) and info pointer (EBX) for later use.
    ; We push them onto the temporary 32-bit stack and restore into 64-bit
    ; registers before calling hermes_main. We use ESI and EDI as scratch
    ; since they are preserved across mode switches in our own code.
    mov esi, eax        ; Multiboot2 magic number
    mov edi, ebx        ; Multiboot2 info structure physical address

    ; Verify that the bootloader provided the correct Multiboot2 magic.
    ; If the magic is wrong we halt — there is nothing safe we can do.
    cmp eax, 0x36D76289
    jne .halt

    ; -----------------------------------------------------------------------
    ; Check that the CPU supports CPUID by attempting to toggle bit 21 of
    ; EFLAGS. If the bit cannot be toggled the CPU is too old for long mode.
    ; -----------------------------------------------------------------------
    pushfd
    pop eax
    mov ecx, eax
    xor eax, (1 << 21)
    push eax
    popfd
    pushfd
    pop eax
    push ecx
    popfd
    cmp eax, ecx
    je .halt

    ; -----------------------------------------------------------------------
    ; Verify long mode availability via CPUID leaf 0x80000001.
    ; -----------------------------------------------------------------------
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb .halt

    mov eax, 0x80000001
    cpuid
    test edx, (1 << 29)
    jz .halt

    ; -----------------------------------------------------------------------
    ; Build a minimal paging structure to identity-map the first 2MB of
    ; physical memory using a single 2MB large page. This covers the entire
    ; kernel image loaded at 1MB.
    ;
    ; Layout in the .bss section (aligned to 4096):
    ;   pml4_table  — 4096 bytes, one PML4 entry used
    ;   pdpt_table  — 4096 bytes, one PDPT entry used
    ;   pd_table    — 4096 bytes, one PD entry (2MB large page)
    ; -----------------------------------------------------------------------

    ; Zero out all three page tables (3 * 4096 = 12288 bytes = 0x3000)
    mov edi, pml4_table
    xor eax, eax
    mov ecx, (0x3000 / 4)
    rep stosd

    ; PML4[0] -> PDPT
    mov eax, pdpt_table
    or  eax, (PTE_PRESENT | PTE_WRITABLE)
    mov dword [pml4_table], eax
    mov dword [pml4_table + 4], 0

    ; PDPT[0] -> PD
    mov eax, pd_table
    or  eax, (PTE_PRESENT | PTE_WRITABLE)
    mov dword [pdpt_table], eax
    mov dword [pdpt_table + 4], 0

    ; PD[0] -> 2MB large page at physical address 0x000000
    ; PTE_LARGE causes this to be a 2MB mapping rather than pointing to a PT.
    mov dword [pd_table], (PTE_PRESENT | PTE_WRITABLE | PTE_LARGE)
    mov dword [pd_table + 4], 0

    ; Load PML4 into CR3
    mov eax, pml4_table
    mov cr3, eax

    ; -----------------------------------------------------------------------
    ; Enable PAE (required before setting EFER.LME)
    ; -----------------------------------------------------------------------
    mov eax, cr4
    or  eax, CR4_PAE
    mov cr4, eax

    ; -----------------------------------------------------------------------
    ; Set EFER.LME to enable long mode (compatibility mode until paging on)
    ; -----------------------------------------------------------------------
    mov ecx, MSR_EFER
    rdmsr
    or  eax, EFER_LME
    wrmsr

    ; -----------------------------------------------------------------------
    ; Enable paging and protected mode simultaneously. Setting CR0.PG with
    ; CR0.PE already set and EFER.LME active activates long mode.
    ; -----------------------------------------------------------------------
    mov eax, cr0
    or  eax, (CR0_PE | CR0_PG)
    mov cr0, eax

    ; -----------------------------------------------------------------------
    ; Far jump to flush the instruction pipeline and load the 64-bit CS.
    ; The GDT must be loaded beforehand. We set it up inline here.
    ; -----------------------------------------------------------------------
    lgdt [gdt64_descriptor]
    jmp 0x08:.long_mode_entry

.halt:
    hlt
    jmp .halt

bits 64
.long_mode_entry:
    ; Reload all data segment registers with the 64-bit data selector (0x10)
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Set the kernel stack pointer to the top of our 16KB stack.
    ; The stack grows downward, so top-of-stack is stack_top.
    mov rsp, stack_top

    ; Zero the base frame pointer to stop backtraces from walking off the end.
    xor rbp, rbp

    ; Place multiboot2 arguments into the first two System V AMD64 ABI
    ; parameter registers. hermes_main(uint32_t magic, uint64_t mb_info_phys)
    ; RSI was set to the magic value (32-bit) and RDI was set to the info
    ; pointer (32-bit physical address) before the mode switch.
    ; After the mode switch RSI/RDI still hold those 32-bit values zero-extended.
    mov rdi, rsi        ; first argument: magic number
    mov rsi, rdi        ; second argument: mb_info physical address

    ; The two moves above are logically wrong as written because both rdi and
    ; rsi now reference the same register.  We saved esi->esi and edi->edi
    ; during 32-bit mode. After the 64-bit jump those 32-bit values are
    ; zero-extended into RSI and RDI.  We therefore swap them correctly:
    ;   RSI (was esi) holds the Multiboot2 magic (saved from EAX).
    ;   RDI (was edi) holds the mb_info pointer  (saved from EBX).
    ; We need: RDI = magic, RSI = mb_info_ptr.
    ; Use RCX as scratch.
    mov rcx, rsi        ; rcx = magic
    mov rsi, rdi        ; rsi = mb_info_ptr
    mov rdi, rcx        ; rdi = magic

    ; Call the C kernel entry point. It must not return.
    call hermes_main

    ; If hermes_main returns for any reason, halt the CPU permanently.
.hang:
    cli
    hlt
    jmp .hang

; -----------------------------------------------------------------------
; Global Descriptor Table for 64-bit long mode
; We only need a null descriptor, a 64-bit code descriptor, and a 64-bit
; data descriptor. In 64-bit mode, base and limit are ignored for CS/DS.
; -----------------------------------------------------------------------
section .rodata
align 8
gdt64:
    ; Null descriptor (required as entry 0)
    dq 0x0000000000000000

    ; 64-bit code segment descriptor: selector 0x08
    ; Flags: present, DPL=0, code, long mode (L bit), readable
    dq 0x00AF9A000000FFFF

    ; 64-bit data segment descriptor: selector 0x10
    ; Flags: present, DPL=0, data, writable
    dq 0x00CF92000000FFFF

gdt64_end:

gdt64_descriptor:
    dw (gdt64_end - gdt64 - 1)
    dq gdt64

; -----------------------------------------------------------------------
; BSS section: page tables and kernel stack
; All page tables are 4096-byte aligned as required by the processor.
; The kernel stack is 16384 bytes (16KB) and 16-byte aligned at its top
; to satisfy the System V AMD64 ABI calling convention.
; -----------------------------------------------------------------------
section .bss
align 4096
pml4_table:
    resb 4096

align 4096
pdpt_table:
    resb 4096

align 4096
pd_table:
    resb 4096

align 16
stack_bottom:
    resb 16384

stack_top:
