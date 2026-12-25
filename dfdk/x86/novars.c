/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/novars.c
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
/* For platforms without UEFI variables */
#include "../hal.h"


int hal_var_next( HalVar *v, int first ) {

    (void)v;
    (void)first;
    return 1;
}


long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max ) {

    (void)v;
    (void)attr;
    (void)buf;
    (void)max;
    return -1;
}
