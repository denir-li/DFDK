/*
 * DFDD - Denir Firmware Debug Driver
 * File: windows/dfddw.h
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
 * Between the Windows driver dfdd.sys and dfdk.exe
 * Windows 驅動程式 dfdd.sys 與 dfdk.exe 之間的介面
 */
#ifndef DFDDW_H
#define DFDDW_H

#define DFDDW_VERSION       3       /* of this interface / 此介面的版本 */
#define DFDDW_NAME          "dfdd"
#define DFDDW_DATA_SIZE     256

/*
 * The only request. Input and output are a struct dfddw_req_t.
 * 唯一的請求。輸入與輸出都是 struct dfddw_req_t。
 */
#define DFDDW_IOCTL         CTL_CODE( FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS )

enum {

    DFDDW_VERSION_CHECK = 0,        /* returns DFDDW_VERSION in addr / 在 addr 傳回 DFDDW_VERSION */
    /*
     * addr as in ECAM: bus << 20 | dev << 15 | fun << 12 | reg, but only up to
     * reg 255
     * addr 格式同 ECAM：bus << 20 | dev << 15 | fun << 12 | reg，但 reg 最大只到
     * 255
     */
    DFDDW_PCI,
    DFDDW_MEM,
    DFDDW_IO,
    DFDDW_CMOS,
    DFDDW_MSR                       /* addr: CPU << 32 | number, size 8 / addr：CPU << 32 | 編號，size 為 8 */
};

struct dfddw_req_t {

    unsigned int        space;
    unsigned int        write;      /* 0: read, 1: write / 0：讀取，1：寫入 */
    unsigned long long  addr;
    unsigned int        size;       /* 1 - 256, returns the bytes accessed / 1 - 256，傳回實際存取的位元組數 */
    /*
     * Width of one access: 1, 2 or 4. addr and size are multiples.
     * 單次存取的寬度：1、2 或 4。addr 與 size 必須是它的倍數。
     */
    unsigned int        width;
    unsigned char       data[ DFDDW_DATA_SIZE ];
};

#endif
