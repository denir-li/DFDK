/*
 * DFDK - Denir Firmware Debug Kit
 * File: screen_pci.c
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


#define ROWS_PER_PAGE   20


int pci_show_device = 1;        /* 0: device list */

static PCIData pci_list[ DFDK_MAX_PCIDEV ];
static int last_index;          /* number of devices */
static int curr_index;
static int lightbar;
static int cfg_page;
static int decoded;             /* as text */


/* Whether the capability list has PCI Express */
static int is_pcie( const PCIData *p ) {

    uint16_t value = 0;
    int pos, tries;

    if( hal_pci_read16( p->bus, p->dev, p->fun, 0x06, &value ) || !(value & 0x10)
        || hal_pci_read16( p->bus, p->dev, p->fun, 0x34, &value ) ) {

        return 0;
    }

    // Bounded, the list may be broken
    for( tries = 0 ; tries < 48 ; tries++ ) {

        pos = value & 0xfc;
        if( (pos < 0x40) || hal_pci_read16( p->bus, p->dev, p->fun, pos, &value ) || (value == 0xffff) ) {

            return 0;
        }
        if( (value & 0xff) == 0x10 ) {

            return 1;
        }
        value >>= 8;
    }

    return 0;
}


int pci_scan( int maxbus ) {

    int bus, dev, fun, col;
    uint16_t id;
    PCIData *p;

    last_index = 0;
    for( bus = 0 ; bus <= maxbus ; bus++ ) {

        for( dev = 0 ; dev <= 0x1f ; dev++ ) {

            col = tui_text( 10, 25, WHITE_BLUE, "Bus = " );
            col = tui_hex( 10, col, WHITE_BLUE, bus, 2 );
            col = tui_text( 10, col, WHITE_BLUE, ", Dev = " );
            col = tui_hex( 10, col, WHITE_BLUE, dev, 2 );
            tui_flush();

            for( fun = 0 ; fun <= 0x07 ; fun++ ) {

                if( hal_pci_read16( bus, dev, fun, 0, &id ) ) {

                    return 1;
                }

                if( (id == 0xffff) || (last_index >= DFDK_MAX_PCIDEV) ) {

                    continue;
                }

                // Yes, it's a PCI device
                p = &pci_list[ last_index++ ];
                p->bus = bus;
                p->dev = dev;
                p->fun = fun;
                p->venid = id;

                if( hal_pci_read16( bus, dev, fun, 2, &p->devid ) ) {

                    return 1;
                }
                p->pcie = is_pcie( p );
            }
        }
    }

    return 0;
}


static int config_len( void ) {

    return (hal_caps() & HAL_CAP_PCIEXT) ? 4096 : HAL_PAGE_SIZE;
}


int pci_region( int i, SnapRegion *r ) {

    if( i >= last_index ) {

        return 0;
    }

    r->space = SNAP_PCI;
    r->bus = pci_list[ i ].bus;
    r->dev = pci_list[ i ].dev;
    r->fun = pci_list[ i ].fun;
    r->start = 0;
    r->len = config_len();
    return 1;
}


int pci_find( void ) {

    PCIData *p;
    char id[ 12 ];
    int i, at;

    for( i = 1 ; i <= last_index ; i++ ) {

        at = (curr_index + lightbar + i) % last_index;
        p = &pci_list[ at ];
        text_hex( text_add( text_hex( id, p->venid, 4 ), ":" ), p->devid, 4 );
        if( find_in( p->ventxt ) || find_in( p->devtxt ) || find_in( id ) ) {

            list_goto( at, last_index, ROWS_PER_PAGE, &curr_index, &lightbar );
            return 1;
        }
    }

    return 0;
}


void pci_mark( int i, int changed ) {

    pci_list[ i ].changed = changed;
}


int pci_offset( void ) {

    return cfg_page * HAL_PAGE_SIZE + hex_cursor();
}


void pci_goto( int page ) {

    cfg_page = page;
}


void pci_names( const char *path ) {

    size_t len;
    const char *text = sys_load_file( path, &len );

#ifdef DFDK_EMBED
    if( !text ) {

        text = embed_pciids;
        len = embed_pciids_end - embed_pciids;
    }
#endif

    if( text ) {

        pciids_lookup( text, len, pci_list, last_index );
    }
}


static uint32_t dword( const uint8_t *p ) {

    return p[ 0 ] | (p[ 1 ] << 8) | (p[ 2 ] << 16) | ((uint32_t)p[ 3 ] << 24);
}


/* Base address registers. High dword first, as in a 64-bit address. */
static void print_bars( const uint8_t *cfg ) {

    int type = cfg[ 0x0e ] & 0x7f;
    int i, col, slots = (type == 0) ? 6 : (type == 1) ? 2 : 0;
    uint32_t low, high;

    for( i = 0 ; i < 6 ; i++ ) {

        if( i >= slots ) {

            tui_text( 13 + i, 56, CYAN_BLUE, "---:" );
            continue;
        }

        low = dword( cfg + 0x10 + i * 4 );
        high = 0;

        if( low & 0x01 ) {

            col = tui_text( 13 + i, 56, CYAN_BLUE, "I/O: " );
            low &= ~0x03u;
        }
        else {

            col = tui_text( 13 + i, 56, CYAN_BLUE, "Mem: " );
            if( ((low & 0x06) == 0x04) && ((i + 1) < slots) ) {

                // 64-bit, takes the next register too
                high = dword( cfg + 0x14 + i * 4 );
                tui_text( 14 + i, 56, CYAN_BLUE, "  (64-bit)" );
            }
            low &= ~0x0fu;
        }

        col = tui_hex( 13 + i, col, CYAN_BLUE, high, 8 );
        tui_hex( 13 + i, col + 1, CYAN_BLUE, low, 8 );

        if( (cfg[ 0x10 + i * 4 ] & 0x07) == 0x04 && (i + 1) < slots ) {

            i++;
        }
    }

    col = tui_text( 20, 56, CYAN_BLUE, "ROM: " );
    if( type <= 1 ) {

        tui_hex( 20, col, CYAN_BLUE, dword( cfg + (type ? 0x38 : 0x30) ) & ~0x7ffu, 8 );
    }
}


static int device_screen( int key ) {

    static uint8_t cfg[ HAL_PAGE_SIZE ], page[ HAL_PAGE_SIZE ];
    const uint8_t *shown, *old;
    PCIData *p;
    int col, pages = config_len() / HAL_PAGE_SIZE;

    if( !last_index ) {

        tui_text( 10, 25, WHITE_BLUE, "No PCI device found" );
        return 0;
    }

    if( (key == 'l') || (key == 'L') || (decoded && (key == HKEY_ESC)) ) {

        decoded = !decoded;
        hex_edit.input = 0;
        key = HKEY_NONE;
        text_enter();
    }

    if( decoded ) {

        if( (key == ']') || (key == '[') ) {

            curr_index = (curr_index + ((key == ']') ? 1 : last_index - 1)) % last_index;
            cfg_page = 0;
            text_enter();
        }
        p = &pci_list[ curr_index ];
        return text_screen( p->bus, p->dev, p->fun, config_len(), key );
    }

    if( key == HKEY_PGDN ) {

        curr_index = (curr_index + 1) % last_index;
        cfg_page = 0;
    }
    else if( key == HKEY_PGUP ) {

        curr_index = (curr_index + last_index - 1) % last_index;
        cfg_page = 0;
    }
    else if( (key == ']') || (key == '[') ) {

        cfg_page = (cfg_page + ((key == ']') ? 1 : pages - 1)) % pages;
        hex_edit.input = 0;
    }

    else if( (key == HKEY_UP) && !hex_edit.row && cfg_page ) {

        // Over the border into the next page
        cfg_page--;
        hex_edit.row = 15;
        hex_edit.input = 0;
        key = HKEY_NONE;
    }
    else if( (key == HKEY_DOWN) && (hex_edit.row == 15) && (cfg_page < (pages - 1)) ) {

        cfg_page++;
        hex_edit.row = 0;
        hex_edit.input = 0;
        key = HKEY_NONE;
    }

    p = &pci_list[ curr_index ];
    hex_width( 0 );

    if( hex_key( key ) && hal_pci_write( p->bus, p->dev, p->fun, cfg_page * HAL_PAGE_SIZE + hex_cursor()
                                       , hex_edit.value, hex_edit.width ) ) {

        return 1;
    }

    if( hal_pci_read_page( p->bus, p->dev, p->fun, 0, cfg )
        || (cfg_page && hal_pci_read_page( p->bus, p->dev, p->fun, cfg_page, page )) ) {

        return 1;
    }


    //
    // Device Name
    //
    if( p->ventxt[ 0 ] ) {

        col = tui_text( 1, 1, CYAN_BLUE, "Vendor: " );
        tui_textn( 1, col, CYAN_BLUE, p->ventxt, 62 );
    }
    else {

        tui_text( 1, 1, CYAN_BLUE, "Unknown Vendor" );
    }

    if( p->devtxt[ 0 ] ) {

        col = tui_text( 2, 1, CYAN_BLUE, "Device: " );
        tui_textn( 2, col, CYAN_BLUE, p->devtxt, 62 );
    }
    else {

        tui_text( 2, 1, CYAN_BLUE, "Unknown Device" );
    }


    //
    // PCI information
    //
    tui_text( 4, 56, CYAN_BLUE, "Refresh    : ON" );
    tui_text( 5, 56, CYAN_BLUE, "Decoded    : (L)" );
    col = tui_text( 6, 56, CYAN_BLUE, "Data Width : " );
    col = tui_text( 6, col, CYAN_BLUE, (hex_edit.width == 1) ? "8" : (hex_edit.width == 2) ? "16" : "32" );
    tui_text( 6, col, CYAN_BLUE, " bits" );

    col = tui_text( 8, 56, CYAN_BLUE, "VID:DID = " );
    col = tui_hex( 8, col, CYAN_BLUE, p->venid, 4 );
    col = tui_text( 8, col, CYAN_BLUE, ":" );
    tui_hex( 8, col, CYAN_BLUE, p->devid, 4 );

    col = tui_text( 9, 56, CYAN_BLUE, "Rev ID        : " );
    tui_hex( 9, col, CYAN_BLUE, cfg[ 0x08 ], 2 );
    col = tui_text( 10, 56, CYAN_BLUE, "Int Line (IRQ): " );
    tui_hex( 10, col, CYAN_BLUE, cfg[ 0x3c ], 2 );
    col = tui_text( 11, 56, CYAN_BLUE, "Int Pin       : " );
    tui_hex( 11, col, CYAN_BLUE, cfg[ 0x3d ], 2 );

    print_bars( cfg );

    if( pages > 1 ) {

        col = tui_text( 22, 56, CYAN_BLUE, "[ ] Config Page: " );
        tui_hex( 22, col, CYAN_BLUE, cfg_page, 1 );
    }


    //
    // PCI bus, device, function number
    //
    col = tui_text( 22, 0, WHITE_BLUE, p->pcie ? "Type: PCIe   Bus " : "Type: PCI    Bus " );
    col = tui_hex( 22, col, WHITE_BLUE, p->bus, 2 );
    col = tui_text( 22, col, WHITE_BLUE, "    Device " );
    col = tui_hex( 22, col, WHITE_BLUE, p->dev, 2 );
    col = tui_text( 22, col, WHITE_BLUE, "    Function " );
    tui_hex( 22, col, WHITE_BLUE, p->fun, 2 );


    hex_offsets( cfg_page * HAL_PAGE_SIZE, cfg_page * HAL_PAGE_SIZE );
    shown = cfg_page ? page : cfg;
    snap_view( SNAP_PCI, p->bus, p->dev, p->fun, 0, config_len() );
    old = snap_old( SNAP_PCI, p->bus, p->dev, p->fun, cfg_page * HAL_PAGE_SIZE, shown );
    hex_bytes( shown, old );
    snap_draw( old, shown );

    return 0;
}


static void list_key( int key ) {

    // Show a full page if possible
    if( (curr_index + ROWS_PER_PAGE) > last_index ) {

        curr_index = last_index - ROWS_PER_PAGE;
        if( curr_index < 0 ) {

            curr_index = 0;
        }
    }

    switch( key ) {

        case HKEY_UP:
            if( lightbar > 0 ) {

                lightbar--;
            }
            else if( curr_index > 0 ) {

                curr_index--;
            }
            break;

        case HKEY_DOWN:
            if( (curr_index + lightbar + 1) >= last_index ) {

                break;
            }
            if( (lightbar + 1) < ROWS_PER_PAGE ) {

                lightbar++;
            }
            else {

                curr_index++;
            }
            break;

        case HKEY_PGDN:
            curr_index += ROWS_PER_PAGE;
            if( curr_index > (last_index - ROWS_PER_PAGE) ) {

                curr_index = last_index - ROWS_PER_PAGE;
            }
            if( curr_index < 0 ) {

                curr_index = 0;
            }
            lightbar = 0;
            break;

        case HKEY_PGUP:
            curr_index -= ROWS_PER_PAGE;
            if( curr_index < 0 ) {

                curr_index = 0;
            }
            lightbar = 0;
            break;
    }
}


static void list_screen( int key ) {

    int i, row, col, attr;
    PCIData *p;

    list_key( key );

    tui_text( 1, 0, BLACK_GREEN, " Name (* PCIe)                                    Vendor  Device  Bus# Dev# Fun# " );

    for( i = curr_index ; (i < (curr_index + ROWS_PER_PAGE)) && (i < last_index) ; i++ ) {

        p = &pci_list[ i ];
        row = 2 + i - curr_index;
        attr = ((i - curr_index) == lightbar) ? BLACK_YELLOW : p->changed ? CHANGED : WHITE_BLUE;

        col = tui_text( row, 0, attr, p->pcie ? "*" : " " );
        col = p->ventxt[ 0 ] ? tui_textn( row, col, attr, p->ventxt, 12 )
                             : tui_hex( row, col, attr, p->venid, 4 );
        col = tui_text( row, col, attr, ", " );
        if( p->devtxt[ 0 ] ) {

            tui_textn( row, col, attr, p->devtxt, 34 );
        }
        else {

            tui_hex( row, col, attr, p->devid, 4 );
        }

        tui_hex( row, 50, WHITE_BLUE, p->venid, 4 );
        tui_hex( row, 58, WHITE_BLUE, p->devid, 4 );
        tui_hex( row, 67, WHITE_BLUE, p->bus, 2 );
        tui_hex( row, 72, WHITE_BLUE, p->dev, 2 );
        tui_hex( row, 77, WHITE_BLUE, p->fun, 2 );
        if( p->changed ) {

            tui_text( row, 49, CHANGED, "!" );
        }
    }

    snap_view( SNAP_PCI_LIST, 0, 0, 0, 0, 0 );
    snap_draw( NULL, NULL );
}


int pci_screen( int key ) {

    SnapRegion r;

    if( !pci_show_device ) {

        decoded = (key == 'l') || (key == 'L');
        if( ((key != HKEY_ENTER) && !decoded) || !last_index ) {

            list_screen( key );
            return 0;
        }

        curr_index += lightbar;
        cfg_page = 0;
        pci_show_device = 1;
        key = HKEY_NONE;
        text_enter();

        if( pci_region( curr_index, &r ) ) {

            snap_view( r.space, r.bus, r.dev, r.fun, r.start, r.len );
            snap_device();
        }
    }

    return device_screen( key );
}
