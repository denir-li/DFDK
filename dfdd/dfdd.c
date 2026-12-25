/*
 * DFDD - Denir Firmware Debug Driver
 * File: dfdd.c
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
#include <linux/module.h>
#include <linux/init.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>

#include <linux/cpu.h>
#include <linux/smp.h>
#include <asm/msr.h>

#include "dfdd.h"


#define DFDD_GET( DATA )                                                \
    if( copy_from_user( &DATA, argp, sizeof( DATA ) ) ) return -EFAULT

#define DFDD_PUT( DATA )                                                \
    return copy_to_user( argp, &DATA, sizeof( DATA ) ) ? -EFAULT : 0


DEFINE_SPINLOCK( dfdd_lock );


// Commands come in byte, word, dword order
static int dfdd_size( unsigned int cmd, unsigned int first ) {

    return 1 << (cmd - first);
}


/* Access size for 256 bytes. Only aligned accesses stay within a page. */
static int dfdd_mass_size( unsigned int size, unsigned long long addr ) {

    return (((size == 2) || (size == 4)) && !(addr & (size - 1))) ? size : 1;
}


static long dfdd_ioctl( struct file *file, unsigned int cmd, unsigned long arg ) {

    union {

        struct dfdd_pci_t   pci;
        struct dfdd_pcie_t  pcie;
        struct dfdd_mem_t   mem;
        struct dfdd_io_t    io;
        struct dfdd_msr_t   msr;
    } d;
    u32 low, high;
    void __user *argp = (void __user *)arg;

    DBGPRINT( "cmd %u\n", cmd );

    switch( cmd ) {


        //
        // PCI Functions
        //
        case DFDD_PCI_READ_BYTE:
        case DFDD_PCI_READ_WORD:
        case DFDD_PCI_READ_DWORD:
            DFDD_GET( d.pci );
            d.pci.buf = dfdd_pci_read( d.pci.bus, d.pci.dev, d.pci.fun, d.pci.reg, dfdd_size( cmd, DFDD_PCI_READ_BYTE ) );
            DFDD_PUT( d.pci );

        case DFDD_PCI_WRITE_BYTE:
        case DFDD_PCI_WRITE_WORD:
        case DFDD_PCI_WRITE_DWORD:
            DFDD_GET( d.pci );
            return dfdd_pci_write( d.pci.bus, d.pci.dev, d.pci.fun, d.pci.reg, d.pci.buf, dfdd_size( cmd, DFDD_PCI_WRITE_BYTE ) );

        case DFDD_PCI_READ_256BYTE:
            DFDD_GET( d.pci );
            dfdd_pci_read_mass( d.pci.bus, d.pci.dev, d.pci.fun, 0, d.pci.mass_buf );
            DFDD_PUT( d.pci );


        //
        // PCIe Functions, 4KB configuration space
        //
        case DFDD_PCIE_READ_BYTE:
        case DFDD_PCIE_READ_WORD:
        case DFDD_PCIE_READ_DWORD:
            DFDD_GET( d.pcie );
            d.pcie.buf = dfdd_pci_read( d.pcie.bus, d.pcie.dev, d.pcie.fun, d.pcie.reg, dfdd_size( cmd, DFDD_PCIE_READ_BYTE ) );
            DFDD_PUT( d.pcie );

        case DFDD_PCIE_WRITE_BYTE:
        case DFDD_PCIE_WRITE_WORD:
        case DFDD_PCIE_WRITE_DWORD:
            DFDD_GET( d.pcie );
            return dfdd_pci_write( d.pcie.bus, d.pcie.dev, d.pcie.fun, d.pcie.reg, d.pcie.buf, dfdd_size( cmd, DFDD_PCIE_WRITE_BYTE ) );

        case DFDD_PCIE_READ_256BYTE:
            DFDD_GET( d.pcie );
            dfdd_pci_read_mass( d.pcie.bus, d.pcie.dev, d.pcie.fun, d.pcie.reg, d.pcie.mass_buf );
            DFDD_PUT( d.pcie );


        //
        // Memory Functions
        //
        case DFDD_MEM_READ_BYTE:
        case DFDD_MEM_READ_WORD:
        case DFDD_MEM_READ_DWORD:
            DFDD_GET( d.mem );
            d.mem.buf = dfdd_mem_read( d.mem.addr, dfdd_size( cmd, DFDD_MEM_READ_BYTE ) );
            DFDD_PUT( d.mem );

        case DFDD_MEM_WRITE_BYTE:
        case DFDD_MEM_WRITE_WORD:
        case DFDD_MEM_WRITE_DWORD:
            DFDD_GET( d.mem );
            return dfdd_mem_write( d.mem.buf, d.mem.addr, dfdd_size( cmd, DFDD_MEM_WRITE_BYTE ) );

        case DFDD_MEM_READ_256BYTE:
            DFDD_GET( d.mem );
            dfdd_mem_read_256byte( &d.mem, dfdd_mass_size( d.mem.buf, d.mem.addr ) );
            DFDD_PUT( d.mem );


        //
        // IO Functions
        //
        case DFDD_IO_READ_BYTE:
        case DFDD_IO_READ_WORD:
        case DFDD_IO_READ_DWORD:
            DFDD_GET( d.io );
            d.io.buf = dfdd_io_read( d.io.addr, dfdd_size( cmd, DFDD_IO_READ_BYTE ) );
            DFDD_PUT( d.io );

        case DFDD_IO_WRITE_BYTE:
        case DFDD_IO_WRITE_WORD:
        case DFDD_IO_WRITE_DWORD:
            DFDD_GET( d.io );
            dfdd_io_write( d.io.buf, d.io.addr, dfdd_size( cmd, DFDD_IO_WRITE_BYTE ) );
            return 0;

        case DFDD_IO_READ_256BYTE:
            DFDD_GET( d.io );
            dfdd_io_read_256byte( &d.io, dfdd_mass_size( d.io.buf, d.io.addr ) );
            DFDD_PUT( d.io );


        //
        // MSR Functions
        //
        case DFDD_MSR_READ:
            DFDD_GET( d.msr );
            if( (d.msr.cpu >= nr_cpu_ids) || !cpu_online( d.msr.cpu ) ) {

                return -ENXIO;
            }
            if( rdmsr_safe_on_cpu( d.msr.cpu, d.msr.idx, &low, &high ) ) {

                return -EIO;
            }
            d.msr.value = ((unsigned long long)high << 32) | low;
            DFDD_PUT( d.msr );

        case DFDD_MSR_WRITE:
            DFDD_GET( d.msr );
            if( (d.msr.cpu >= nr_cpu_ids) || !cpu_online( d.msr.cpu ) ) {

                return -ENXIO;
            }
            return wrmsr_safe_on_cpu( d.msr.cpu, d.msr.idx, (u32)d.msr.value, (u32)(d.msr.value >> 32) ) ? -EIO : 0;
    }

    return -EINVAL;
}


static const struct file_operations dfdd_fops = {

    .owner          =   THIS_MODULE,
    .unlocked_ioctl =   dfdd_ioctl,
    .compat_ioctl   =   dfdd_ioctl,
};


static struct miscdevice dfdd_dev = {

    .minor      =   100,
    .name       =   "dfdd",
    .fops       =   &dfdd_fops,
};


static int __init dfdd_init( void ) {

    int ret;

    printk( KERN_INFO "dfdd: Denir Firmware Debug Driver Version %s\n", DFDD_VERSION );

    // Register character device
    ret = misc_register( &dfdd_dev );
    if( ret < 0 ) {

        printk( KERN_ERR "dfdd: cannot register device (%d)\n", ret );
    }

    return ret;
}


static void __exit dfdd_exit( void ) {

    misc_deregister( &dfdd_dev );
    printk( KERN_INFO "dfdd: driver unloaded.\n" );
}


module_init( dfdd_init );
module_exit( dfdd_exit );

MODULE_AUTHOR( "Merck Hung <merckhung@gmail.com>" );
MODULE_DESCRIPTION( "Denir Firmware Debug I/O Control Driver" );
MODULE_LICENSE( "GPL" );
