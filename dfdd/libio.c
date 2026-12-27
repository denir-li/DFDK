/*
 * DFDD - Denir Firmware Debug Driver
 * File: libio.c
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
 * I/O ports for the kernel module.
 * 核心模組的 I/O port 存取。
 */
#include <linux/module.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <asm/io.h>

#include "dfdd.h"


extern spinlock_t dfdd_lock;


/*
 * Reads one port with an access of 1, 2 or 4 bytes. The address wraps at 64K,
 * as there are no more ports.
 *
 * 以 1、2 或 4 位元組的寬度讀取一個埠。位址超過 64K 會繞回，因為 I/O 空間只有
 * 這麼大。
 */
unsigned int dfdd_io_read( unsigned int addr, int size ) {

    unsigned long flags;
    unsigned int value;

    addr &= 0xffff;
    // The lock keeps this apart from the index and data accesses of other commands
    // 以 lock 避免和其他命令的 index/data 存取互相干擾
    spin_lock_irqsave( &dfdd_lock, flags );

    switch( size ) {

        case 1:     value = inb( addr );    break;
        case 2:     value = inw( addr );    break;
        default:    value = inl( addr );    break;
    }

    spin_unlock_irqrestore( &dfdd_lock, flags );
    return value;
}


/*
 * Writes one port with an access of 1, 2 or 4 bytes.
 * 以 1、2 或 4 位元組的寬度寫入一個埠。
 */
void dfdd_io_write( unsigned int value, unsigned int addr, int size ) {

    unsigned long flags;

    addr &= 0xffff;
    spin_lock_irqsave( &dfdd_lock, flags );

    switch( size ) {

        case 1:     outb( value, addr );    break;
        case 2:     outw( value, addr );    break;
        default:    outl( value, addr );    break;
    }

    spin_unlock_irqrestore( &dfdd_lock, flags );
}


/*
 * Reads 256 bytes of ports, size bytes at a time.
 * 讀取連續 256 位元組的埠，每次存取 size 位元組。
 */
void dfdd_io_read_256byte( struct dfdd_io_t *pio, int size ) {

    unsigned int value;
    int i;

    for( i = 0 ; i < DFDD_MASSBUF_SIZE ; i += size ) {

        value = dfdd_io_read( pio->addr + i, size );
        memcpy( pio->mass_buf + i, &value, size );
    }
}
