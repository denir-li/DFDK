/*
 * DFDD - Denir Firmware Debug Driver
 * File: libpci_x86.c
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
 * PCI and PCIe configuration space for the kernel module.
 * 核心模組的 PCI 與 PCIe 組態空間存取。
 */
#include <linux/module.h>
#include <linux/pci.h>
#include <linux/spinlock.h>
#include <asm/io.h>

#include "dfdd.h"


extern spinlock_t dfdd_lock;


/*
 * Buses the kernel knows are accessed through the PCI core. That shares the
 * kernel's own lock (0xCF8/0xCFC is a stateful register pair) and reaches the
 * PCIe extended space through ECAM. Any other bus falls back to 0xCF8/0xCFC,
 * which covers the first 256 bytes only.
 *
 * 核心已知的匯流排透過 PCI core 存取。如此可共用核心自己的 lock（0xCF8/0xCFC
 * 是有狀態的一對暫存器），也能透過 ECAM 存取 PCIe 延伸空間。其他匯流排則退回使
 * 用 0xCF8/0xCFC，只能存取前 256 位元組。
 */
static struct pci_bus *dfdd_find_bus( unsigned char bus ) {

    return pci_find_bus( 0, bus );
}


/*
 * The value for port 0xCF8 that selects a register: enable bit, bus, device,
 * function, and the dword it is in.
 *
 * 寫入 0xCF8 埠以選取暫存器的值：致能位元、匯流排、裝置、功能，以及暫存器所在
 * 的 dword。
 */
static unsigned int dfdd_conf1_addr( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg ) {

    return 0x80000000 | (bus << 16) | ((dev & 0x1f) << 11) | ((fun & 0x07) << 8) | (reg & 0xfc);
}


/*
 * What reading a device that does not exist gives, for this size.
 * 讀取不存在的裝置時應得到的值（依寬度而定）。
 */
static unsigned int dfdd_all_ones( int size ) {

    return 0xffffffff >> (32 - size * 8);
}


/*
 * Reads one register, reg is 0 - 4095. All ones if there is no such device or
 * the register is not reachable.
 *
 * 讀取一個暫存器，reg 為 0 - 4095。裝置不存在或無法存取該暫存器時，傳回全為 1
 * 的值。
 */
unsigned int dfdd_pci_read( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, int size ) {

    struct pci_bus *pbus = dfdd_find_bus( bus );
    unsigned int devfn = PCI_DEVFN( dev & 0x1f, fun & 0x07 );
    unsigned int value = 0xffffffff, orig_idx;
    unsigned long flags;
    u16 word;
    u8 byte;

    if( (reg + size > 4096) || (reg & (size - 1)) ) {

        return dfdd_all_ones( size );
    }

    if( pbus ) {

        switch( size ) {

            case 1:
                return pci_bus_read_config_byte( pbus, devfn, reg, &byte ) ? 0xff : byte;
            case 2:
                return pci_bus_read_config_word( pbus, devfn, reg, &word ) ? 0xffff : word;
            default:
                return pci_bus_read_config_dword( pbus, devfn, reg, &value ) ? 0xffffffff : value;
        }
    }

    if( reg > 0xff ) {

        return dfdd_all_ones( size );
    }

    spin_lock_irqsave( &dfdd_lock, flags );

    // Put back what was selected before, somebody may be in the middle of an access
    // 事後還原原本選取的位址，因為可能有人正存取到一半
    orig_idx = inl( DFDD_PCI_ADDR_PORT );
    outl( dfdd_conf1_addr( bus, dev, fun, reg ), DFDD_PCI_ADDR_PORT );

    switch( size ) {

        case 1:     value = inb( DFDD_PCI_DATA_PORT + (reg & 3) );  break;
        case 2:     value = inw( DFDD_PCI_DATA_PORT + (reg & 2) );  break;
        default:    value = inl( DFDD_PCI_DATA_PORT );              break;
    }

    outl( orig_idx, DFDD_PCI_ADDR_PORT );

    spin_unlock_irqrestore( &dfdd_lock, flags );
    return value;
}


/*
 * Writes exactly the requested bytes. Writing back the whole dword would
 * also clear write-1-to-clear bits next to them, such as PCI Status when
 * only PCI Command is changed.
 *
 * 只寫入指定的位元組。若把整個 dword 寫回去，會連帶清除旁邊「寫 1 清除」的位
 * 元，例如只想修改 PCI Command 時卻清掉 PCI Status。
 */
int dfdd_pci_write( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, unsigned int value, int size ) {

    struct pci_bus *pbus = dfdd_find_bus( bus );
    unsigned int devfn = PCI_DEVFN( dev & 0x1f, fun & 0x07 );
    unsigned int orig_idx;
    unsigned long flags;
    int ret;

    if( (reg + size > 4096) || (reg & (size - 1)) ) {

        return -EINVAL;
    }

    if( pbus ) {

        switch( size ) {

            case 1:     ret = pci_bus_write_config_byte( pbus, devfn, reg, value );     break;
            case 2:     ret = pci_bus_write_config_word( pbus, devfn, reg, value );     break;
            default:    ret = pci_bus_write_config_dword( pbus, devfn, reg, value );    break;
        }
        return ret ? -EIO : 0;
    }

    if( reg > 0xff ) {

        return -EINVAL;
    }

    spin_lock_irqsave( &dfdd_lock, flags );

    orig_idx = inl( DFDD_PCI_ADDR_PORT );
    outl( dfdd_conf1_addr( bus, dev, fun, reg ), DFDD_PCI_ADDR_PORT );

    switch( size ) {

        case 1:     outb( value, DFDD_PCI_DATA_PORT + (reg & 3) );  break;
        case 2:     outw( value, DFDD_PCI_DATA_PORT + (reg & 2) );  break;
        default:    outl( value, DFDD_PCI_DATA_PORT );              break;
    }

    outl( orig_idx, DFDD_PCI_ADDR_PORT );

    spin_unlock_irqrestore( &dfdd_lock, flags );
    return 0;
}


/*
 * Reads 256 bytes from reg on, always 32 bits at a time.
 * 從 reg 起讀取 256 位元組，固定每次以 32 位元存取。
 */
void dfdd_pci_read_mass( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, unsigned char *buf ) {

    unsigned int i, value;

    reg &= ~0x03;
    for( i = 0 ; i < DFDD_MASSBUF_SIZE ; i += 4 ) {

        value = dfdd_pci_read( bus, dev, fun, reg + i, 4 );
        buf[ i ]     = value;
        buf[ i + 1 ] = value >> 8;
        buf[ i + 2 ] = value >> 16;
        buf[ i + 3 ] = value >> 24;
    }
}
