/*
 * LFDK - Linux Firmware Debug Kit
 * File: x86/x86.h
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir.li@gmail.com>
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
 * Direct hardware access. Parts, each used by the platforms that need it:
 *   io.c, cmos.c   port access, with I/O privilege
 *   ecam.c         PCIe extended configuration space
 *   x86.c          PCI and memory for platforms without an OS
 * ecam.c and x86.c use the phys_* functions, which the platform provides.
 */
#ifndef LFDK_X86_H
#define LFDK_X86_H

#include <stdint.h>

uint8_t phys_read8( uint64_t addr );        /* 0xFF if not mapped */
void phys_write8( uint64_t addr, uint8_t value );


/*
 * Find the PCIe configuration space through ACPI. rsdp is the physical
 * address of the "RSD PTR " structure, or 0 to search the BIOS area.
 */
void x86_find_ecam( uint64_t rsdp );
int x86_has_ecam( void );

/* If the platform knows it already. base is the address of bus 0. */
void x86_set_ecam( uint64_t base, int first, int last );

/* Physical address of a register, 0 if it is not reachable through ECAM */
uint64_t x86_ecam_addr( int bus, int dev, int fun, int reg );


static inline uint8_t x86_inb( uint16_t port ) {

    uint8_t value;
    __asm__ __volatile__( "inb %1, %0" : "=a"( value ) : "Nd"( port ) );
    return value;
}

static inline uint32_t x86_inl( uint16_t port ) {

    uint32_t value;
    __asm__ __volatile__( "inl %1, %0" : "=a"( value ) : "Nd"( port ) );
    return value;
}

static inline void x86_outb( uint8_t value, uint16_t port ) {

    __asm__ __volatile__( "outb %0, %1" : : "a"( value ), "Nd"( port ) );
}

static inline void x86_outl( uint32_t value, uint16_t port ) {

    __asm__ __volatile__( "outl %0, %1" : : "a"( value ), "Nd"( port ) );
}

#endif
