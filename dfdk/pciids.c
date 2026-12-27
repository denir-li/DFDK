/*
 * DFDK - Denir Firmware Debug Kit
 * File: pciids.c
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
 * The PCI ID database, pci.ids. It is searched as plain text, without
 * building anything in memory, as some platforms have little of it.
 *
 * PCI ID 資料庫 pci.ids。直接以純文字搜尋，不在記憶體中另建資料結構，因為有些
 * 平台的記憶體很少。
 */
#include "hal.h"
#include "dfdk.h"


/*
 * Four hex digits, or -1
 * 四位十六進位數字，不是則為 -1
 */
static int parse_id( const char *p, const char *end ) {

    int i, digit, id = 0;

    if( (end - p) < 4 ) {

        return -1;
    }

    for( i = 0 ; i < 4 ; i++ ) {

        digit = hex_digit( p[ i ] );
        if( digit < 0 ) {

            return -1;
        }
        id = (id << 4) | digit;
    }

    return id;
}


/*
 * Copies a name up to the end of the line, shortened to what a list entry
 * holds.
 *
 * 複製名稱直到行尾，並截短到清單項目可容納的長度。
 */
static void copy_name( char *to, const char *p, const char *end ) {

    int i;

    // The ID is followed by two spaces
    // ID 之後有兩個空白
    for( p += 4 ; (p < end) && (*p == ' ') ; p++ );

    for( i = 0 ; (p < end) && (*p != '\r') && (i < DFDK_MAX_PCINAME) ; i++ ) {

        to[ i ] = *p++;
    }
    to[ i ] = 0;
}


static const char *ids_text;       /* kept for pciids_name() / 保留供 pciids_name() 使用 */
static size_t ids_len;


/*
 * Fill in the names of all devices in one pass over the PCI ID database:
 *
 * vendor  vendor_name
 * <TAB>device  device_name
 * <TAB><TAB>subvendor subdevice  subsystem_name
 *
 * 只掃描 PCI ID 資料庫一次，就填入所有裝置的名稱：
 */
void pciids_lookup( const char *text, size_t len, PCIData *list, int count ) {

    const char *p = text, *end = text + len, *eol;
    int i, id, ven = -1;

    ids_text = text;
    ids_len = len;

    for( ; p < end ; p = eol + 1 ) {

        for( eol = p ; (eol < end) && (*eol != '\n') ; eol++ );

        if( (p == eol) || (*p == '#') ) {

            continue;
        }

        // Vendors begin in the first column, their devices with one tab, subsystems with two
        // 廠商從第一欄開始，其裝置前有一個 tab，子系統則有兩個
        if( *p != '\t' ) {

            // The device class list ("C 00  ...") follows the last vendor
            // 裝置類別清單（"C 00  ..."）接在最後一個廠商之後
            ven = parse_id( p, eol );
            if( ven < 0 ) {

                if( (*p == 'C') && ((p + 1) < eol) && (p[ 1 ] == ' ') ) {

                    break;
                }
                continue;
            }

            for( i = 0 ; i < count ; i++ ) {

                if( list[ i ].venid == ven ) {

                    copy_name( list[ i ].ventxt, p, eol );
                }
            }
        }
        else if( ven >= 0 ) {

            id = parse_id( p + 1, eol );
            if( id < 0 ) {

                continue;
            }

            for( i = 0 ; i < count ; i++ ) {

                if( (list[ i ].venid == ven) && (list[ i ].devid == id) ) {

                    copy_name( list[ i ].devtxt, p + 1, eol );
                }
            }
        }
    }
}


/*
 * Whether the line begins with the key, and a space after it
 * 判斷該行是否以此鍵值開頭，且其後接著空白
 */
static int has_key( const char *p, const char *eol, const char *key ) {

    for( ; *key && (p < eol) && (*p == *key) ; p++, key++ );

    return !*key && (p < eol) && (*p == ' ');
}


/*
 * One name, by what its line and the ones above it begin with, in lower case:
 * "8086", "1533", "8086 0001", or "C 02", "00", "00" for a class. Keys that are
 * not needed are NULL. Returns 0 if there is none.
 *
 * 查詢單一名稱，以該行與其上層各行的開頭（小寫）為鍵值：裝置用 "8086"、"1533"
 * 、"8086 0001"，類別用 "C 02"、"00"、"00"。不需要的鍵值填 NULL。找不到時傳回
 * 0。
 */
int pciids_name( char *to, int size, const char *key1, const char *key2, const char *key3 ) {

    const char *keys[ 4 ] = { key1, key2, key3, NULL };
    const char *p = ids_text, *end = p + ids_len, *eol;
    int depth, found = 0, i;

    for( ; p && (p < end) ; p = eol + 1 ) {

        for( eol = p ; (eol < end) && (*eol != '\n') ; eol++ );

        if( (p == eol) || (*p == '#') || (*p == '\r') ) {

            continue;
        }

        for( depth = 0 ; (p < eol) && (*p == '\t') ; depth++, p++ );

        if( depth < found ) {

            // The part below the last key is over
            // 上一個鍵值之下的部分已經結束
            return 0;
        }
        if( (depth > found) || !has_key( p, eol, keys[ depth ] ) ) {

            continue;
        }

        found++;
        if( keys[ found ] ) {

            continue;
        }

        p += text_length( keys[ depth ] );
        for( ; (p < eol) && (*p == ' ') ; p++ );
        for( i = 0 ; (p < eol) && (*p != '\r') && (i < (size - 1)) ; i++ ) {

            to[ i ] = *p++;
        }
        to[ i ] = 0;
        return 1;
    }

    return 0;
}
