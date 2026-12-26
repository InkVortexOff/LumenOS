; Lumen OS - Multiboot2 header and 32 -> 64 bit trampoline

MB_MAGIC    equ 0xE85250D6
MB_ARCH     equ 0

section .multiboot
align 8
mb_header:
    dd MB_MAGIC
    dd MB_ARCH
    dd mb_header_end - mb_header
    dd -(MB_MAGIC + MB_ARCH + (mb_header_end - mb_header))

    ; framebuffer request: 1280x800x32
    align 8
    dw 5
    dw 0
    dd 20
    dd 1280
    dd 800
    dd 32

    ; end tag
    align 8
    dw 0
    dw 0
    dd 8
mb_header_end:

section .text
bits 32
global _start
extern kmain

_start:
    cli
    mov esp, boot_stack_top
    mov [mb_magic], eax
    mov [mb_info], ebx

    ; zero page tables and boot stack area
    mov edi, pml4
    mov ecx, (pd_tables_end - pml4) / 4
    xor eax, eax
    rep stosd

    ; PML4[0] -> PDPT
    mov eax, pdpt
    or eax, 0x03
    mov [pml4], eax

    ; PDPT[0..3] -> PD[0..3]
    mov ecx, 0
.map_pdpt:
    mov eax, pd_base
    mov edx, ecx
    shl edx, 12
    add eax, edx
    or eax, 0x03
    mov [pdpt + ecx * 8], eax
    inc ecx
    cmp ecx, 4
    jb .map_pdpt

    ; PD: identity map 4 GiB with 2 MiB pages
    mov ecx, 0
    mov eax, 0x83
.map_pd:
    mov [pd_base + ecx * 8], eax
    mov dword [pd_base + ecx * 8 + 4], 0
    add eax, 0x200000
    inc ecx
    cmp ecx, 2048
    jb .map_pd

    ; CR3
    mov eax, pml4
    mov cr3, eax

    ; enable PAE
    mov eax, cr4
    or eax, (1 << 5)
    mov cr4, eax

    ; enable long mode (EFER.LME)
    mov ecx, 0xC0000080
    rdmsr
    or eax, (1 << 8)
    wrmsr

    ; enable paging
    mov eax, cr0
    or eax, (1 << 31) | (1 << 0)
    mov cr0, eax

    lgdt [gdt64_ptr]
    jmp 0x08:long_mode_entry

bits 64
long_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov rsp, stack_top
    xor rbp, rbp

    mov edi, [rel mb_magic]
    mov esi, [rel mb_info]
    call kmain

.hang:
    cli
    hlt
    jmp .hang

section .rodata
align 16
gdt64:
    dq 0
    dq 0x00AF9A000000FFFF        ; 0x08: 64-bit code
    dq 0x00CF92000000FFFF        ; 0x10: data
gdt64_end:

gdt64_ptr:
    dw gdt64_end - gdt64 - 1
    dq gdt64

section .data
align 8
mb_magic: dd 0
mb_info:  dd 0

section .bss
align 4096
pml4:      resb 4096
pdpt:      resb 4096
pd_base:   resb 4096 * 4
pd_tables_end:

align 16
boot_stack: resb 32768
boot_stack_top:

align 16
stack_bottom: resb 65536
stack_top:

section .note.GNU-stack noalloc noexec nowrite progbits
