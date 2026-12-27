/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/msr.c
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
 * MSRs for platforms without an OS. An access to one that does not exist is a
 * general protection fault. It is caught with an interrupt table of our own,
 * which is only in use during the access.
 *
 * 供沒有作業系統的平台使用的 MSR 存取。存取不存在的 MSR 會造成 general
 * protection fault，因此以自己的中斷表攔截，且只在存取期間使用。
 */
#include <cpuid.h>

#include "../hal.h"
#include "x86.h"


#define CPUID_MSR       0x20            /* leaf 1, EDX */
#define CR4_CET         0x800000
#define VECTOR_GP       13
#define GATE_INTERRUPT  0x8e00

typedef struct {

    uint16_t    offset_low;
    uint16_t    selector;
    uint16_t    type;
    uint16_t    offset_mid;
#ifdef __x86_64__
    uint32_t    offset_high;
    uint32_t    reserved;
#endif

} Gate;

typedef struct {

    uint16_t    limit;
    uintptr_t   base;

} __attribute__(( packed )) TablePtr;

static Gate gates[ 256 ] __attribute__(( aligned( 16 ) ));
static TablePtr ours = { sizeof( gates ) - 1, 0 }, theirs;


/*
 * Goes on at the address in ESI/RSI, with EDI set
 * 從 ESI/RSI 指定的位址繼續執行，並設定 EDI
 */
void x86_msr_fault( void );

__asm__( ".text\n"
         ".globl x86_msr_fault\n"
         "x86_msr_fault:\n"
#ifdef __x86_64__
         "    addq $8, %rsp\n"
         "    movq %rsi, (%rsp)\n"
         "    movl $1, %edi\n"
         "    iretq\n"
#else
         "    addl $4, %esp\n"
         "    movl %esi, (%esp)\n"
         "    movl $1, %edi\n"
         "    iret\n"
#endif
);


/*
 * Reads or writes one MSR on this CPU. Nonzero if it does not exist or
 * refuses the value.
 *
 * 在此 CPU 上讀取或寫入一個 MSR。不存在或拒絕該值時傳回非零。
 */
int x86_msr( int write, uint32_t idx, uint64_t *value ) {

    unsigned int eax, ebx, ecx, edx;
    uintptr_t cr4, handler = (uintptr_t)x86_msr_fault;
    uint32_t low = *value, high = *value >> 32;
    uint16_t cs;
    int i, fault = 0;

    if( !__get_cpuid( 1, &eax, &ebx, &ecx, &edx ) || !(edx & CPUID_MSR) ) {

        return 1;
    }

    // A shadow stack would not let the handler change its return address
    // shadow stack 不允許處理程式修改返回位址
    __asm__ __volatile__( "mov %%cr4, %0" : "=r"( cr4 ) );
    if( cr4 & CR4_CET ) {

        return 1;
    }

    // Keep what is there for the other vectors, NMI above all
    // 保留其他向量既有的處理程式，尤其是 NMI
    __asm__ __volatile__( "sidt %0" : "=m"( theirs ) );
    for( i = 0 ; (i < 256) && (((i + 1) * sizeof( Gate )) <= ((size_t)theirs.limit + 1)) ; i++ ) {

        gates[ i ] = ((const volatile Gate *)theirs.base)[ i ];
    }

    // Only the general protection fault goes to our own handler
    // 只有 general protection fault 交給我們自己的處理程式
    __asm__ __volatile__( "mov %%cs, %0" : "=r"( cs ) );
    gates[ VECTOR_GP ].offset_low = handler;
    gates[ VECTOR_GP ].offset_mid = handler >> 16;
    gates[ VECTOR_GP ].selector = cs;
    gates[ VECTOR_GP ].type = GATE_INTERRUPT;
#ifdef __x86_64__
    gates[ VECTOR_GP ].offset_high = handler >> 32;
    gates[ VECTOR_GP ].reserved = 0;
#endif
    ours.base = (uintptr_t)gates;

    // With interrupts off: our table, the access, their table again. ESI/RSI holds label 2,
    // where the handler continues after a fault.
    // 在關閉中斷的狀態下：換上我們的中斷表、存取 MSR、再換回原本的表。ESI/RSI 存放標籤 2 的位
    // 址，發生例外時處理程式會由該處繼續執行。
    __asm__ __volatile__(
#ifdef __x86_64__
        "pushfq\n\t"
        "cli\n\t"
        "leaq 2f(%%rip), %%rsi\n\t"
#else
        "pushfl\n\t"
        "cli\n\t"
        "movl $2f, %%esi\n\t"
#endif
        "lidt %[ours]\n\t"
        "testl %[write], %[write]\n\t"
        "jnz 1f\n\t"
        "rdmsr\n\t"
        "jmp 2f\n"
        "1:\n\t"
        "wrmsr\n"
        "2:\n\t"
        "lidt %[theirs]\n\t"
#ifdef __x86_64__
        "popfq"
#else
        "popfl"
#endif
        : "+a"( low ), "+d"( high ), "+D"( fault )
        : "c"( idx ), [write] "b"( write ), [ours] "m"( ours ), [theirs] "m"( theirs )
        : "esi", "cc", "memory" );

    if( fault ) {

        return 1;
    }

    *value = ((uint64_t)high << 32) | low;
    return 0;
}


/*
 * How many CPUs can be chosen for MSRs.
 * 可供選擇以存取 MSR 的 CPU 數量。
 */
int hal_cpu_count( void ) {

    // The others are asleep
    // 其他 CPU 處於休眠狀態
    return 1;
}


/*
 * Reads one MSR. Nonzero if the CPU or the system refuses it.
 * 讀取一個 MSR。CPU 或系統拒絕時傳回非零。
 */
int hal_msr_read( int cpu, uint32_t idx, uint64_t *value ) {

    (void)cpu;
    *value = 0;
    return x86_msr( 0, idx, value );
}


/*
 * Writes one MSR. Nonzero if the CPU or the system refuses it.
 * 寫入一個 MSR。CPU 或系統拒絕時傳回非零。
 */
int hal_msr_write( int cpu, uint32_t idx, uint64_t value ) {

    (void)cpu;
    return x86_msr( 1, idx, &value );
}
