/*
 * DFDK - Denir Firmware Debug Kit
 * File: pciids.c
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
#include "hal.h"
#include "dfdk.h"


/* Four hex digits, or -1 */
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


static void copy_name( char *to, const char *p, const char *end ) {

    int i;

    // The ID is followed by two spaces
    for( p += 4 ; (p < end) && (*p == ' ') ; p++ );

    for( i = 0 ; (p < end) && (*p != '\r') && (i < DFDK_MAX_PCINAME) ; i++ ) {

        to[ i ] = *p++;
    }
    to[ i ] = 0;
}


/*
 * Fill in the names of all devices in one pass over the PCI ID database:
 *
 * vendor  vendor_name
 * <TAB>device  device_name
 * <TAB><TAB>subvendor subdevice  subsystem_name
 */
void pciids_lookup( const char *text, size_t len, PCIData *list, int count ) {

    const char *p = text, *end = text + len, *eol;
    int i, id, ven = -1;

    for( ; p < end ; p = eol + 1 ) {

        for( eol = p ; (eol < end) && (*eol != '\n') ; eol++ );

        if( (p == eol) || (*p == '#') ) {

            continue;
        }

        if( *p != '\t' ) {

            // The device class list ("C 00  ...") follows the last vendor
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
