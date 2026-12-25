/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/nomsr.c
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
/* For platforms that give no access to MSRs */
#include "../hal.h"


int hal_cpu_count( void ) {

    return 0;
}


int hal_msr_read( int cpu, uint32_t idx, uint64_t *value ) {

    (void)cpu;
    (void)idx;
    *value = 0;
    return 1;
}


int hal_msr_write( int cpu, uint32_t idx, uint64_t value ) {

    (void)cpu;
    (void)idx;
    (void)value;
    return 1;
}
