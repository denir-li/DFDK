/*
 * DFDK - Denir Firmware Debug Kit
 * File: linux/direct.h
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
 * Hardware access without the dfdd driver, same results as in hal.h
 * 不使用 dfdd 驅動程式的硬體存取，傳回結果與 hal.h 所述相同
 */
#ifndef DFDK_LINUX_DIRECT_H
#define DFDK_LINUX_DIRECT_H

#include <stdint.h>

void direct_open( void );
void direct_close( void );

int direct_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value );
int direct_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size );
int direct_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf );
int direct_mem_write( uint64_t addr, uint32_t value, int size );
int direct_mem_read_page( uint64_t addr, uint8_t *buf, int size );
int direct_msr( int write, int cpu, uint32_t idx, uint64_t *value );

#endif
