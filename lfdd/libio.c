/*
 * LFDD - Linux Firmware Debug Driver
 * File: libio.c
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
#include <linux/module.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <asm/io.h>

#include "lfdd.h"


extern spinlock_t lfdd_lock;


unsigned int lfdd_io_read( unsigned int addr, int size ) {

    unsigned long flags;
    unsigned int value;

    addr &= 0xffff;
    spin_lock_irqsave( &lfdd_lock, flags );

    switch( size ) {

        case 1:     value = inb( addr );    break;
        case 2:     value = inw( addr );    break;
        default:    value = inl( addr );    break;
    }

    spin_unlock_irqrestore( &lfdd_lock, flags );
    return value;
}


void lfdd_io_write( unsigned int value, unsigned int addr, int size ) {

    unsigned long flags;

    addr &= 0xffff;
    spin_lock_irqsave( &lfdd_lock, flags );

    switch( size ) {

        case 1:     outb( value, addr );    break;
        case 2:     outw( value, addr );    break;
        default:    outl( value, addr );    break;
    }

    spin_unlock_irqrestore( &lfdd_lock, flags );
}


void lfdd_io_read_256byte( struct lfdd_io_t *pio, int size ) {

    unsigned int value;
    int i;

    for( i = 0 ; i < LFDD_MASSBUF_SIZE ; i += size ) {

        value = lfdd_io_read( pio->addr + i, size );
        memcpy( pio->mass_buf + i, &value, size );
    }
}
