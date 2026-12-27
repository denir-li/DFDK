/*
 * DFDD - Denir Firmware Debug Driver
 * File: libi2c_ich.c
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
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
 * Placeholders from LFDK, nothing calls them. SMBus is done by dfdk itself
 * with the I/O ports, see screen_smbus.c.
 *
 * LFDK 留下來的空函式，沒有任何地方呼叫。SMBus 由 dfdk 自己透過 I/O port 存
 * 取，請見 screen_smbus.c。
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/errno.h>
#include <linux/miscdevice.h>
#include <linux/fcntl.h>
#include <linux/proc_fs.h>

#include <linux/delay.h>

#include <asm/io.h>
#include <asm/irq.h>
#include <asm/uaccess.h>

#include <linux/version.h>
#if LINUX_VERSION_CODE < KERNEL_VERSION(3, 4, 0)
#include <asm/system.h>
#endif

#include "dfdd.h"


extern spinlock_t dfdd_lock;


/*
 * Not implemented
 * 未實作
 */
unsigned char dfdd_i2c_read_byte( unsigned int addr ) {

    return 0;
}


/*
 * Not implemented
 * 未實作
 */
unsigned short int dfdd_i2c_read_word( unsigned int addr ) {

	return 0;
}


/*
 * Not implemented
 * 未實作
 */
unsigned int dfdd_i2c_read_dword( unsigned int addr ) {

    return 0;
}


/*
 * Not implemented
 * 未實作
 */
void dfdd_i2c_write_byte( unsigned int value, unsigned int addr ) {

}


/*
 * Not implemented
 * 未實作
 */
void dfdd_i2c_write_word( unsigned int value, unsigned int addr ) {

}


/*
 * Not implemented
 * 未實作
 */
void dfdd_i2c_write_dword( unsigned int value, unsigned int addr ) {

}


/*
 * Not implemented
 * 未實作
 */
void dfdd_i2c_read_256byte( struct dfdd_i2c_t *pi2c ) { 

}


