/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/nomsr.c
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
 * For platforms that give no access to MSRs
 * 供無法存取 MSR 的平台使用
 */
#include "../hal.h"


/*
 * How many CPUs can be chosen for MSRs.
 * 可供選擇以存取 MSR 的 CPU 數量。
 */
int hal_cpu_count( void ) {

    return 0;
}


/*
 * Reads one MSR. Nonzero if the CPU or the system refuses it.
 * 讀取一個 MSR。CPU 或系統拒絕時傳回非零。
 */
int hal_msr_read( int cpu, uint32_t idx, uint64_t *value ) {

    (void)cpu;
    (void)idx;
    *value = 0;
    return 1;
}


/*
 * Writes one MSR. Nonzero if the CPU or the system refuses it.
 * 寫入一個 MSR。CPU 或系統拒絕時傳回非零。
 */
int hal_msr_write( int cpu, uint32_t idx, uint64_t value ) {

    (void)cpu;
    (void)idx;
    (void)value;
    return 1;
}
