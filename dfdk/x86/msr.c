/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/msr.c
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
 * MSRs for platforms without an OS. An access to one that does not exist is a
 * general protection fault. It is caught with an interrupt table of our own,
 * which is only in use during the access.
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


/* Goes on at the address in ESI/RSI, with EDI set */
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
    __asm__ __volatile__( "mov %%cr4, %0" : "=r"( cr4 ) );
    if( cr4 & CR4_CET ) {

        return 1;
    }

    // Keep what is there for the other vectors, NMI above all
    __asm__ __volatile__( "sidt %0" : "=m"( theirs ) );
    for( i = 0 ; (i < 256) && (((i + 1) * sizeof( Gate )) <= ((size_t)theirs.limit + 1)) ; i++ ) {

        gates[ i ] = ((const volatile Gate *)theirs.base)[ i ];
    }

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


int hal_cpu_count( void ) {

    // The others are asleep
    return 1;
}


int hal_msr_read( int cpu, uint32_t idx, uint64_t *value ) {

    (void)cpu;
    *value = 0;
    return x86_msr( 0, idx, value );
}


int hal_msr_write( int cpu, uint32_t idx, uint64_t value ) {

    (void)cpu;
    return x86_msr( 1, idx, &value );
}
