/*
 * DFDK - Denir Firmware Debug Kit
 * File: multiboot/start.S
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir-li@users.noreply.github.com>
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
 *
 * 供 GRUB 等 Multiboot 1 與 2 載入程式使用的進入點。此時 CPU 處於 32 位元保護
 * 模式，使用平坦記憶體區段，分頁與中斷皆已關閉。
 */
#define MB1_MAGIC       0x1badb002
#define MB1_FLAGS       0x00000001      /* modules on page boundaries / 模組對齊分頁邊界 */
#define MB2_MAGIC       0xe85250d6

#define STACK_SIZE      0x4000

    .section .multiboot, "a"

    /*
     * No video request: both versions then stay in EGA text mode
     * 不要求視訊模式：兩個版本都會維持在 EGA 文字模式
     */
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

    .short  4, 0                        /* console flags / 主控台旗標 */
    .long   12
    .long   3                           /* needs a console, text is fine / 需要主控台，文字模式即可 */

    .align 8
    .short  6, 0                        /* modules on page boundaries / 模組對齊分頁邊界 */
    .long   8

    .align 8
    .short  0, 0                        /* end / 結束 */
    .long   8
mb2_end:


    .text
    .globl  _start
_start:
    cli
    cld
    movl    $stack_top, %esp

    /*
     * The loader's GDT may be gone
     * 載入程式的 GDT 可能已不存在
     */
    lgdt    gdt_ptr
    ljmp    $0x08, $1f
1:
    /*
     * Selector 08h is flat code, 10h flat data. EAX and EBX still hold what
     * the loader passed.
     * Selector 08h 為平坦程式碼區段，10h 為平坦資料區段。EAX 與 EBX 仍保有載
     * 入程式傳入的值。
     */
    movw    $0x10, %cx
    movw    %cx, %ds
    movw    %cx, %es
    movw    %cx, %fs
    movw    %cx, %gs
    movw    %cx, %ss

    /*
     * Only NMI has a handler. It could not be masked otherwise.
     * 只有 NMI 有處理程式，因為無法以其他方式遮罩。
     */
    movl    $nmi, %ecx
    movw    %cx, idt + 2 * 8
    movw    $0x08, idt + 2 * 8 + 2
    movw    $0x8e00, idt + 2 * 8 + 4
    shrl    $16, %ecx
    movw    %cx, idt + 2 * 8 + 6
    lidt    idt_ptr

    /*
     * Clear all flags, interrupts stay off
     * 清除所有旗標，中斷維持關閉
     */
    pushl   $0
    popfl

    pushl   $0                          /* keeps the stack aligned / 維持堆疊對齊 */
    pushl   $0
    /*
     * The arguments of multiboot_main( magic, info ), last one first
     * multiboot_main( magic, info ) 的參數，由最後一個開始推入
     */
    pushl   %ebx
    pushl   %eax
    call    multiboot_main              /* does not return / 不會返回 */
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
