/*
 * DFDK - Denir Firmware Debug Kit
 * File: multiboot/start.S
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir.li@gmail.com>
 * Modified from LFDK (Linux Firmware Debug Kit) by Denir Li, 2026.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */
/*
 * Entry point for Multiboot 1 and 2 loaders such as GRUB. They leave the CPU
 * in 32-bit protected mode with flat segments, paging and interrupts off.
 */
#define MB1_MAGIC       0x1badb002
#define MB1_FLAGS       0x00000001      /* modules on page boundaries */
#define MB2_MAGIC       0xe85250d6

#define STACK_SIZE      0x4000

    .section .multiboot, "a"

    /* No video request: both versions then stay in EGA text mode */
    .align 4
    .long   MB1_MAGIC
    .long   MB1_FLAGS
    .long   -(MB1_MAGIC + MB1_FLAGS)

    .align 8
mb2:
    .long   MB2_MAGIC
    .long   0                           /* i386 */
    .long   mb2_end - mb2
    .long   -(MB2_MAGIC + (mb2_end - mb2))

    .short  4, 0                        /* console flags */
    .long   12
    .long   3                           /* needs a console, text is fine */

    .align 8
    .short  6, 0                        /* modules on page boundaries */
    .long   8

    .align 8
    .short  0, 0                        /* end */
    .long   8
mb2_end:


    .text
    .globl  _start
_start:
    cli
    cld
    movl    $stack_top, %esp

    /* The loader's GDT may be gone */
    lgdt    gdt_ptr
    ljmp    $0x08, $1f
1:
    movw    $0x10, %cx
    movw    %cx, %ds
    movw    %cx, %es
    movw    %cx, %fs
    movw    %cx, %gs
    movw    %cx, %ss

    /* Only NMI has a handler. It could not be masked otherwise. */
    movl    $nmi, %ecx
    movw    %cx, idt + 2 * 8
    movw    $0x08, idt + 2 * 8 + 2
    movw    $0x8e00, idt + 2 * 8 + 4
    shrl    $16, %ecx
    movw    %cx, idt + 2 * 8 + 6
    lidt    idt_ptr

    pushl   $0
    popfl

    pushl   $0                          /* keeps the stack aligned */
    pushl   $0
    pushl   %ebx
    pushl   %eax
    call    multiboot_main              /* does not return */
1:
    hlt
    jmp     1b

nmi:
    iret


    .section .rodata
    .align 8
gdt:
    .quad   0
    .quad   0x00cf9a000000ffff
    .quad   0x00cf92000000ffff
gdt_ptr:
    .short  gdt_ptr - gdt - 1
    .long   gdt
idt_ptr:
    .short  3 * 8 - 1
    .long   idt


    .bss
    .align 16
idt:
    .space  3 * 8
    .align 16
    .space  STACK_SIZE
stack_top:

    .section .note.GNU-stack, "", @progbits
