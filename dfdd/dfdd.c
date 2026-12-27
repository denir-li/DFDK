/*
 * DFDD - Denir Firmware Debug Driver
 * File: dfdd.c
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
 * The Linux kernel module: one character device, /dev/dfdd, whose ioctl
 * commands read and write the hardware for dfdk. It is optional, dfdk also
 * works without it. Only root can open the device.
 *
 * Linux 核心模組：建立一個字元裝置 /dev/dfdd，由 ioctl 命令替 dfdk 讀寫硬體。
 * 此模組為選用，沒有它 dfdk 也能執行。只有 root 能開啟這個裝置。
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
// 命令依 byte、word、dword 的順序排列，所以由命令編號的差值就能算出存取寬度。
static int dfdd_size( unsigned int cmd, unsigned int first ) {

    return 1 << (cmd - first);
}


/*
 * Access size for 256 bytes. Only aligned accesses stay within a page.
 * 一次讀 256 位元組時的存取寬度。只有對齊的存取才不會跨越記憶體分頁。
 */
static int dfdd_mass_size( unsigned int size, unsigned long long addr ) {

    return (((size == 2) || (size == 4)) && !(addr & (size - 1))) ? size : 1;
}


/*
 * All commands. The structure for the command is copied from the program, the
 * access is done, and for reads it is copied back with the result. Returns 0
 * or a negative error number.
 *
 * 所有命令的進入點。先從使用者程式複製該命令的結構，執行存取，若是讀取再把結
 * 果複製回去。成功傳回 0，失敗傳回負的錯誤碼。
 */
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

    // Only printed if built with DFDD_DEBUG
    // 只有在定義 DFDD_DEBUG 編譯時才會印出
    DBGPRINT( "cmd %u\n", cmd );

    switch( cmd ) {


        //
        // PCI Functions
        //
        // PCI 功能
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
        // PCIe 功能，4KB 組態空間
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
        // 記憶體功能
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
        // I/O port 功能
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
        // MSR 功能
        case DFDD_MSR_READ:
            DFDD_GET( d.msr );
            if( (d.msr.cpu >= nr_cpu_ids) || !cpu_online( d.msr.cpu ) ) {

                return -ENXIO;
            }
            // The _safe variant returns an error instead of an oops for an MSR that does not exist
            // _safe 版本遇到不存在的 MSR 會傳回錯誤，而不是造成核心 oops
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


/*
 * Called when the module is loaded: creates /dev/dfdd.
 * 載入模組時呼叫：建立 /dev/dfdd。
 */
static int __init dfdd_init( void ) {

    int ret;

    printk( KERN_INFO "dfdd: Denir Firmware Debug Driver Version %s\n", DFDD_VERSION );

    // Register character device
    // 註冊字元裝置
    ret = misc_register( &dfdd_dev );
    if( ret < 0 ) {

        printk( KERN_ERR "dfdd: cannot register device (%d)\n", ret );
    }

    return ret;
}


/*
 * Called when the module is removed.
 * 卸載模組時呼叫。
 */
static void __exit dfdd_exit( void ) {

    misc_deregister( &dfdd_dev );
    printk( KERN_INFO "dfdd: driver unloaded.\n" );
}


module_init( dfdd_init );
module_exit( dfdd_exit );

MODULE_AUTHOR( "Merck Hung <merckhung@gmail.com>" );
MODULE_DESCRIPTION( "Denir Firmware Debug I/O Control Driver" );
MODULE_LICENSE( "GPL" );
