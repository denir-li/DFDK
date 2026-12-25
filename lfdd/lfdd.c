/*
 * LFDD - Linux Firmware Debug Driver
 * File: lfdd.c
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
#include <linux/init.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>

#include <linux/cpu.h>
#include <linux/smp.h>
#include <asm/msr.h>

#include "lfdd.h"


#define LFDD_GET( DATA )                                                \
    if( copy_from_user( &DATA, argp, sizeof( DATA ) ) ) return -EFAULT

#define LFDD_PUT( DATA )                                                \
    return copy_to_user( argp, &DATA, sizeof( DATA ) ) ? -EFAULT : 0


DEFINE_SPINLOCK( lfdd_lock );


// Commands come in byte, word, dword order
static int lfdd_size( unsigned int cmd, unsigned int first ) {

    return 1 << (cmd - first);
}


/* Access size for 256 bytes. Only aligned accesses stay within a page. */
static int lfdd_mass_size( unsigned int size, unsigned long long addr ) {

    return (((size == 2) || (size == 4)) && !(addr & (size - 1))) ? size : 1;
}


static long lfdd_ioctl( struct file *file, unsigned int cmd, unsigned long arg ) {

    union {

        struct lfdd_pci_t   pci;
        struct lfdd_pcie_t  pcie;
        struct lfdd_mem_t   mem;
        struct lfdd_io_t    io;
        struct lfdd_msr_t   msr;
    } d;
    u32 low, high;
    void __user *argp = (void __user *)arg;

    DBGPRINT( "cmd %u\n", cmd );

    switch( cmd ) {


        //
        // PCI Functions
        //
        case LFDD_PCI_READ_BYTE:
        case LFDD_PCI_READ_WORD:
        case LFDD_PCI_READ_DWORD:
            LFDD_GET( d.pci );
            d.pci.buf = lfdd_pci_read( d.pci.bus, d.pci.dev, d.pci.fun, d.pci.reg, lfdd_size( cmd, LFDD_PCI_READ_BYTE ) );
            LFDD_PUT( d.pci );

        case LFDD_PCI_WRITE_BYTE:
        case LFDD_PCI_WRITE_WORD:
        case LFDD_PCI_WRITE_DWORD:
            LFDD_GET( d.pci );
            return lfdd_pci_write( d.pci.bus, d.pci.dev, d.pci.fun, d.pci.reg, d.pci.buf, lfdd_size( cmd, LFDD_PCI_WRITE_BYTE ) );

        case LFDD_PCI_READ_256BYTE:
            LFDD_GET( d.pci );
            lfdd_pci_read_mass( d.pci.bus, d.pci.dev, d.pci.fun, 0, d.pci.mass_buf );
            LFDD_PUT( d.pci );


        //
        // PCIe Functions, 4KB configuration space
        //
        case LFDD_PCIE_READ_BYTE:
        case LFDD_PCIE_READ_WORD:
        case LFDD_PCIE_READ_DWORD:
            LFDD_GET( d.pcie );
            d.pcie.buf = lfdd_pci_read( d.pcie.bus, d.pcie.dev, d.pcie.fun, d.pcie.reg, lfdd_size( cmd, LFDD_PCIE_READ_BYTE ) );
            LFDD_PUT( d.pcie );

        case LFDD_PCIE_WRITE_BYTE:
        case LFDD_PCIE_WRITE_WORD:
        case LFDD_PCIE_WRITE_DWORD:
            LFDD_GET( d.pcie );
            return lfdd_pci_write( d.pcie.bus, d.pcie.dev, d.pcie.fun, d.pcie.reg, d.pcie.buf, lfdd_size( cmd, LFDD_PCIE_WRITE_BYTE ) );

        case LFDD_PCIE_READ_256BYTE:
            LFDD_GET( d.pcie );
            lfdd_pci_read_mass( d.pcie.bus, d.pcie.dev, d.pcie.fun, d.pcie.reg, d.pcie.mass_buf );
            LFDD_PUT( d.pcie );


        //
        // Memory Functions
        //
        case LFDD_MEM_READ_BYTE:
        case LFDD_MEM_READ_WORD:
        case LFDD_MEM_READ_DWORD:
            LFDD_GET( d.mem );
            d.mem.buf = lfdd_mem_read( d.mem.addr, lfdd_size( cmd, LFDD_MEM_READ_BYTE ) );
            LFDD_PUT( d.mem );

        case LFDD_MEM_WRITE_BYTE:
        case LFDD_MEM_WRITE_WORD:
        case LFDD_MEM_WRITE_DWORD:
            LFDD_GET( d.mem );
            return lfdd_mem_write( d.mem.buf, d.mem.addr, lfdd_size( cmd, LFDD_MEM_WRITE_BYTE ) );

        case LFDD_MEM_READ_256BYTE:
            LFDD_GET( d.mem );
            lfdd_mem_read_256byte( &d.mem, lfdd_mass_size( d.mem.buf, d.mem.addr ) );
            LFDD_PUT( d.mem );


        //
        // IO Functions
        //
        case LFDD_IO_READ_BYTE:
        case LFDD_IO_READ_WORD:
        case LFDD_IO_READ_DWORD:
            LFDD_GET( d.io );
            d.io.buf = lfdd_io_read( d.io.addr, lfdd_size( cmd, LFDD_IO_READ_BYTE ) );
            LFDD_PUT( d.io );

        case LFDD_IO_WRITE_BYTE:
        case LFDD_IO_WRITE_WORD:
        case LFDD_IO_WRITE_DWORD:
            LFDD_GET( d.io );
            lfdd_io_write( d.io.buf, d.io.addr, lfdd_size( cmd, LFDD_IO_WRITE_BYTE ) );
            return 0;

        case LFDD_IO_READ_256BYTE:
            LFDD_GET( d.io );
            lfdd_io_read_256byte( &d.io, lfdd_mass_size( d.io.buf, d.io.addr ) );
            LFDD_PUT( d.io );


        //
        // MSR Functions
        //
        case LFDD_MSR_READ:
            LFDD_GET( d.msr );
            if( (d.msr.cpu >= nr_cpu_ids) || !cpu_online( d.msr.cpu ) ) {

                return -ENXIO;
            }
            if( rdmsr_safe_on_cpu( d.msr.cpu, d.msr.idx, &low, &high ) ) {

                return -EIO;
            }
            d.msr.value = ((unsigned long long)high << 32) | low;
            LFDD_PUT( d.msr );

        case LFDD_MSR_WRITE:
            LFDD_GET( d.msr );
            if( (d.msr.cpu >= nr_cpu_ids) || !cpu_online( d.msr.cpu ) ) {

                return -ENXIO;
            }
            return wrmsr_safe_on_cpu( d.msr.cpu, d.msr.idx, (u32)d.msr.value, (u32)(d.msr.value >> 32) ) ? -EIO : 0;
    }

    return -EINVAL;
}


static const struct file_operations lfdd_fops = {

    .owner          =   THIS_MODULE,
    .unlocked_ioctl =   lfdd_ioctl,
    .compat_ioctl   =   lfdd_ioctl,
};


static struct miscdevice lfdd_dev = {

    .minor      =   100,
    .name       =   "lfdd",
    .fops       =   &lfdd_fops,
};


static int __init lfdd_init( void ) {

    int ret;

    printk( KERN_INFO "lfdd: Linux Firmware Debug Driver Version %s\n", LFDD_VERSION );

    // Register character device
    ret = misc_register( &lfdd_dev );
    if( ret < 0 ) {

        printk( KERN_ERR "lfdd: cannot register device (%d)\n", ret );
    }

    return ret;
}


static void __exit lfdd_exit( void ) {

    misc_deregister( &lfdd_dev );
    printk( KERN_INFO "lfdd: driver unloaded.\n" );
}


module_init( lfdd_init );
module_exit( lfdd_exit );

MODULE_AUTHOR( "Merck Hung <merckhung@gmail.com>" );
MODULE_DESCRIPTION( "Linux Firmware Debug I/O Control Driver" );
MODULE_LICENSE( "GPL" );
