/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/novars.c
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
 * For platforms without UEFI variables
 * 供沒有 UEFI 變數的平台使用
 */
#include "../hal.h"


/*
 * The next UEFI variable, from the first one again if first is set. Nonzero
 * after the last.
 *
 * 取得下一個 UEFI 變數；first 不為 0 時從頭開始。超過最後一個時傳回非零。
 */
int hal_var_next( HalVar *v, int first ) {

    (void)v;
    (void)first;
    return 1;
}


/*
 * The contents of a UEFI variable. Returns the length, negative if it failed.
 * 讀取 UEFI 變數的內容。傳回長度，失敗時為負值。
 */
long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max ) {

    (void)v;
    (void)attr;
    (void)buf;
    (void)max;
    return -1;
}
