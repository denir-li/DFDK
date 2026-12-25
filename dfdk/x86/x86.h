/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/x86.h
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
 * Direct hardware access. Parts, each used by the platforms that need it:
 *   io.c, cmos.c   port access, with I/O privilege
 *   ecam.c         PCIe extended configuration space
 *   x86.c          PCI and memory for platforms without an OS
 * ecam.c and x86.c use the phys_* functions, which the platform provides.
 */
#ifndef DFDK_X86_H
#define DFDK_X86_H

#include <stdint.h>

/* size is 1, 2 or 4, addr is aligned to it. All ones if not mapped. */
uint32_t phys_read( uint64_t addr, int size );
void phys_write( uint64_t addr, uint32_t value, int size );

/* 256 bytes of it */
void x86_read_page( uint64_t addr, uint8_t *buf, int size );


/* One access of that size to mapped memory */
static inline uint32_t x86_peek( const volatile void *p, int size ) {

    switch( size ) {

        case 1:     return *(const volatile uint8_t *)p;
        case 2:     return *(const volatile uint16_t *)p;
        default:    return *(const volatile uint32_t *)p;
    }
}

static inline void x86_poke( volatile void *p, uint32_t value, int size ) {

    switch( size ) {

        case 1:     *(volatile uint8_t *)p = value;     break;
        case 2:     *(volatile uint16_t *)p = value;    break;
        default:    *(volatile uint32_t *)p = value;    break;
    }
}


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

static inline uint32_t x86_in( uint16_t port, int size ) {

    uint16_t value;

    if( size == 2 ) {

        __asm__ __volatile__( "inw %1, %0" : "=a"( value ) : "Nd"( port ) );
        return value;
    }
    return (size == 1) ? x86_inb( port ) : x86_inl( port );
}

static inline void x86_outl( uint32_t value, uint16_t port ) {

    __asm__ __volatile__( "outl %0, %1" : : "a"( value ), "Nd"( port ) );
}

static inline void x86_out( uint32_t value, uint16_t port, int size ) {

    switch( size ) {

        case 1:     x86_outb( value, port );    break;
        case 2:     __asm__ __volatile__( "outw %0, %1" : : "a"( (uint16_t)value ), "Nd"( port ) );     break;
        default:    x86_outl( value, port );    break;
    }
}

#endif
