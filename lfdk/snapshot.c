/*
 * LFDK - Linux Firmware Debug Kit
 * File: snapshot.c
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir.li@gmail.com>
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
 * S saves what is on the screen to a file, X compares it with that file and
 * N goes to the next difference. The files are plain copies of the bytes, in
 * the current directory. Their names are made from the address, and short
 * enough for DOS.
 */
#include "hal.h"
#include "lfdk.h"


#define CHUNK       4096                /* a multiple of HAL_PAGE_SIZE */
#define RAM_SIZE    0x10000


static SnapRegion view;                 /* what the current screen shows */
static SnapRegion pending;              /* what is going to be saved     */
static uint64_t save_len = HAL_PAGE_SIZE;

/* Questions */
static int asking;                      /* length input, see hex_address() */
static int confirming;                  /* the file exists                 */

/* The comparison in progress */
static SnapRegion old;
static SnapRegion last;                 /* saved or compared before */
static char old_name[ 24 ];
static int comparing, from_ram;

/* The last copy, if there is no file system */
static uint8_t ram[ RAM_SIZE ];
static SnapRegion ram_region;

static int list_comparing;
static char text[ 81 ];


static int same_place( const SnapRegion *a, const SnapRegion *b ) {

    return (a->space == b->space) && (a->bus == b->bus) && (a->dev == b->dev) && (a->fun == b->fun);
}


static void file_name( const SnapRegion *r, char *name ) {

    switch( r->space ) {

        case SNAP_PCI:
            name = text_hex( name, r->bus, 2 );
            name = text_add( name, "_" );
            name = text_hex( name, r->dev, 2 );
            name = text_add( name, "_" );
            name = text_hex( name, r->fun, 1 );
            text_add( name, ".PCI" );
            break;

        case SNAP_MEM:
            name = text_hex( name, r->start, (r->start >> 32) ? 16 : 8 );
            text_add( name, ".MEM" );
            break;

        case SNAP_IO:
            name = text_hex( name, r->start, 4 );
            text_add( name, ".IO" );
            break;

        case SNAP_CMOS:
            text_add( name, "CMOS.BIN" );
            break;

        case SNAP_MSR:
            msr_file_name( name );
            break;

        default:
            name[ 0 ] = 0;
    }
}


/* 256 bytes at an offset, as they are now */
static int read_page( const SnapRegion *r, uint32_t off, uint8_t *buf ) {

    switch( r->space ) {

        case SNAP_PCI:  return hal_pci_read_page( r->bus, r->dev, r->fun, off / HAL_PAGE_SIZE, buf );
        case SNAP_MEM:  return hal_mem_read_page( r->start + off, buf, hex_edit.width );
        case SNAP_IO:   return hal_io_read_page( r->start + off, buf, hex_edit.width );
        default:        return hal_cmos_read_page( buf );
    }
}


/* Long work shows that it goes on. Returns nonzero if Esc was pressed. */
static int progress( const char *what, uint32_t done, uint32_t all ) {

    int col;

    if( (done & 0xffff) || !done ) {

        return 0;
    }

    tui_clear( 21, 0, 1, TUI_COLS, WHITE_BLUE );
    col = tui_text( 21, 0, YELLOW_RED, what );
    col = tui_hex( 21, col, YELLOW_RED, done, 8 );
    col = tui_text( 21, col, YELLOW_RED, " of " );
    col = tui_hex( 21, col, YELLOW_RED, all, 8 );
    tui_text( 21, col, YELLOW_RED, "h, Esc stops" );
    tui_flush();
    return con_getkey() == HKEY_ESC;
}


enum { SAVED, SAVED_IN_RAM, NOT_SAVED, SAVE_FAILED };

static int save( const SnapRegion *r ) {

    static uint8_t chunk[ CHUNK ];
    char name[ 24 ];
    uint32_t off, len, i;

    file_name( r, name );
    for( off = 0 ; off < r->len ; off += len ) {

        len = r->len - off;
        if( len > CHUNK ) {

            len = CHUNK;
        }

        for( i = 0 ; i < len ; i += HAL_PAGE_SIZE ) {

            if( read_page( r, off + i, chunk + i ) ) {

                return SAVE_FAILED;
            }
        }

        if( sys_write_file( name, off, chunk, len ) ) {

            if( off || (r->len > RAM_SIZE) ) {

                return NOT_SAVED;
            }

            // No place for files. One copy fits in memory.
            for( i = 0 ; i < r->len ; i += HAL_PAGE_SIZE ) {

                if( read_page( r, i, ram + i ) ) {

                    return SAVE_FAILED;
                }
            }
            ram_region = *r;
            return SAVED_IN_RAM;
        }

        if( progress( "Saving ", off + len, r->len ) ) {

            return NOT_SAVED;
        }
    }

    return SAVED;
}


/* Bytes of the saved copy. Returns how many there are, negative without one. */
static long read_old( uint32_t off, uint8_t *buf, uint32_t len ) {

    uint32_t i;

    if( !from_ram ) {

        return sys_read_file( old_name, off, buf, len );
    }

    for( i = 0 ; (i < len) && ((off + i) < ram_region.len) ; i++ ) {

        buf[ i ] = ram[ off + i ];
    }
    return i;
}


/* Counts the differences. Returns negative without a copy. */
static long compare( const SnapRegion *r ) {

    static uint8_t chunk[ CHUNK ];
    uint8_t now[ HAL_PAGE_SIZE ];
    long len, i, differ = 0;
    uint32_t off = 0;

    old = *r;
    file_name( r, old_name );

    from_ram = 0;
    len = read_old( 0, chunk, CHUNK );
    if( (len < 0) && ram_region.len && same_place( r, &ram_region ) && (r->start == ram_region.start) ) {

        from_ram = 1;
        len = read_old( 0, chunk, CHUNK );
    }
    if( len <= 0 ) {

        return -1;
    }

    for( ; len > 0 ; len = read_old( off, chunk, CHUNK ) ) {

        for( i = 0 ; i < len ; i++ ) {

            if( !(i % HAL_PAGE_SIZE) && read_page( r, off + i, now ) ) {

                return -1;
            }
            differ += (chunk[ i ] != now[ i % HAL_PAGE_SIZE ]);
        }
        off += len;
        if( progress( "Comparing ", off, old.len ) ) {

            break;
        }
        if( len < CHUNK ) {

            break;
        }
    }

    old.len = off;
    last = old;
    return differ;
}


/* From the address on the screen, or from an earlier one that includes it */
static long compare_here( void ) {

    SnapRegion r = last;
    long differ = compare( &view );

    if( (differ < 0) && r.len && same_place( &view, &r )
        && (view.start >= r.start) && (view.start < (r.start + r.len)) ) {

        differ = compare( &r );
    }

    return differ;
}


/*
 * Interface to the screens
 */
void snap_view( int space, int bus, int dev, int fun, uint64_t start, uint32_t len ) {

    view.space = space;
    view.bus = bus;
    view.dev = dev;
    view.fun = fun;
    view.start = start;
    view.len = len;
}


/*
 * The 256 bytes at addr as they were. Bytes that are not in the copy are the
 * same as now. NULL if this is not being compared.
 */
const uint8_t *snap_old( int space, int bus, int dev, int fun, uint64_t addr, const uint8_t *now ) {

    static uint8_t result[ HAL_PAGE_SIZE ], cache[ HAL_PAGE_SIZE ];
    static uint64_t cached;
    static long cached_len;
    SnapRegion place = { space, bus, dev, fun, 0, 0 };
    uint64_t off;
    int i;

    if( !comparing || !same_place( &place, &old ) || (addr < old.start) || (addr >= (old.start + old.len)) ) {

        return NULL;
    }

    off = addr - old.start;
    if( (comparing == 1) || (cached != off) ) {

        // 1: the comparison is new
        comparing = 2;
        cached = off;
        cached_len = read_old( off, cache, HAL_PAGE_SIZE );
    }

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        result[ i ] = (i < cached_len) ? cache[ i ] : now[ i ];
    }

    return result;
}


static void next_difference( void ) {

    uint8_t now[ HAL_PAGE_SIZE ], was[ HAL_PAGE_SIZE ];
    uint32_t at, pages, n, off, i, first;
    long len;

    at = view.start - old.start + hex_cursor();
    if( view.space == SNAP_PCI ) {

        at = pci_offset();
    }
    first = at + hex_edit.width;
    if( (view.space != SNAP_PCI) && ((view.start < old.start) || (at >= old.len)) ) {

        // Somewhere else, so from the beginning
        at = first = 0;
    }
    pages = (old.len + HAL_PAGE_SIZE - 1) / HAL_PAGE_SIZE;

    // The current page twice: after the cursor, and up to it at the end
    for( n = 0 ; n <= pages ; n++ ) {

        off = ((at / HAL_PAGE_SIZE + n) % pages) * HAL_PAGE_SIZE;
        len = read_old( off, was, HAL_PAGE_SIZE );
        if( read_page( &old, off, now ) || (len < 0) ) {

            break;
        }

        for( i = n ? 0 : first - off ; (long)i < len ; i++ ) {

            if( now[ i ] != was[ i ] ) {

                switch( old.space ) {

                    case SNAP_PCI:  pci_goto( off / HAL_PAGE_SIZE );    break;
                    case SNAP_MEM:  mem_goto( old.start + off );        break;
                    case SNAP_IO:   io_goto( old.start + off );         break;
                }
                hex_edit.row = i / LFDK_BYTE_PER_LINE;
                hex_edit.col = i % LFDK_BYTE_PER_LINE;
                return;
            }
        }

        if( progress( "Searching ", n * HAL_PAGE_SIZE, old.len ) ) {

            return;
        }
    }

    lfdk_message( "No other differences" );
}


/*
 * All PCI devices, one file for each
 */
static void save_all( void ) {

    SnapRegion r;
    char *p = text;
    int i, result = SAVED;

    for( i = 0 ; pci_region( i, &r ) && (result == SAVED) ; i++ ) {

        result = save( &r );
    }

    if( result != SAVED ) {

        lfdk_message( "Cannot write the files" );
        return;
    }

    p = text_add( p, "Saved " );
    p = text_dec( p, i );
    text_add( p, " devices, one file each" );
    lfdk_message( text );
}


static void compare_all( void ) {

    SnapRegion r;
    char *p = text;
    long differ;
    int i, changed = 0, missing = 0;

    list_comparing = !list_comparing;
    comparing = 0;

    for( i = 0 ; pci_region( i, &r ) ; i++ ) {

        differ = list_comparing ? compare( &r ) : 0;
        changed += (differ > 0);
        missing += (differ < 0);
        pci_mark( i, differ > 0 );
    }

    if( !list_comparing ) {

        return;
    }

    if( i && (missing == i) ) {

        list_comparing = 0;
        lfdk_message( "Nothing saved yet to compare with, S saves" );
        return;
    }

    p = text_dec( p, changed );
    p = text_add( p, " devices differ" );
    if( missing ) {

        p = text_add( p, ", " );
        p = text_dec( p, missing );
        p = text_add( p, " not saved" );
    }
    text_add( p, ". Enter shows the differences, X ends it." );
    lfdk_message( text );
}


/* A device was chosen in the list */
void snap_device( void ) {

    comparing = list_comparing && (compare( &view ) >= 0);
}


/*
 * Keys
 */
static void do_save( void ) {

    char name[ 24 ], *p = text;
    int result;

    file_name( &pending, name );

    if( pending.space == SNAP_PCI_LIST ) {

        save_all();
        return;
    }
    if( pending.space == SNAP_MSR ) {

        msr_save( name );
        return;
    }

    // Would be compared with a file that is being replaced
    comparing = 0;

    result = save( &pending );
    if( (result == SAVED) || (result == SAVED_IN_RAM) ) {

        last = pending;
    }

    switch( result ) {

        case SAVED:
            p = text_add( p, "Saved " );
            p = text_hex( p, pending.len, 8 );
            p = text_add( p, "h bytes to " );
            text_add( p, name );
            lfdk_message( text );
            break;

        case SAVED_IN_RAM:
            lfdk_message( "No files here. Kept in memory, X compares with it." );
            break;

        case NOT_SAVED:
            lfdk_message( "Not or not completely saved" );
            break;

        default:
            lfdk_message( "Cannot read this" );
    }
}


static void confirm_save( uint32_t len ) {

    SnapRegion r = view;
    char name[ 24 ];
    uint8_t byte;

    pending = view;
    pending.len = len;

    if( (r.space == SNAP_PCI_LIST) && !pci_region( 0, &r ) ) {

        return;
    }

    file_name( &r, name );
    if( sys_read_file( name, 0, &byte, 1 ) >= 0 ) {

        confirming = 1;
        return;
    }
    do_save();
}


int snap_asking( void ) {

    return asking || confirming;
}


/* While snap_asking() all keys go here */
void snap_answer( int key ) {

    if( confirming ) {

        if( key != HKEY_NONE ) {

            confirming = 0;
            if( key == HKEY_ENTER ) {

                do_save();
            }
        }
        return;
    }

    hex_address( key, &save_len, &asking );
    if( asking || (key != HKEY_ENTER) ) {

        return;
    }

    // Files on FAT end at 4GB, and nobody would wait for that
    if( !save_len || (save_len > 0x10000000) ) {

        save_len = HAL_PAGE_SIZE;
        lfdk_message( "1 to 10000000h bytes are possible" );
        return;
    }
    confirm_save( save_len );
}


void snap_key( int key ) {

    long differ;
    char *p = text;

    if( view.space == SNAP_NONE ) {

        return;
    }

    switch( key ) {

        case 's':
        case 'S':
            if( view.space == SNAP_MEM ) {

                asking = 1;
                return;
            }
            confirm_save( view.len );
            return;

        case 'x':
        case 'X':
            if( view.space == SNAP_PCI_LIST ) {

                compare_all();
                return;
            }
            if( view.space == SNAP_MSR ) {

                char name[ 24 ];

                file_name( &view, name );
                msr_compare( name );
                return;
            }
            if( comparing && same_place( &view, &old ) ) {

                comparing = 0;
                return;
            }

            differ = compare_here();
            comparing = (differ >= 0);
            if( !comparing ) {

                lfdk_message( "Nothing saved yet from this address to compare with, S saves" );
                return;
            }
            p = text_dec( p, differ );
            p = text_add( p, " bytes differ from " );
            p = text_add( p, from_ram ? "the copy in memory" : old_name );
            text_add( p, ". (N)ext, X ends it." );
            lfdk_message( text );
            return;

        case 'n':
        case 'N':
            if( view.space == SNAP_MSR ) {

                msr_next();
            }
            else if( comparing && same_place( &view, &old ) ) {

                next_difference();
            }
            return;
    }
}


/* The line above the status line */
void snap_draw( const uint8_t *was, const uint8_t *now ) {

    char name[ 24 ];
    int col, at = hex_cursor();

    if( asking ) {

        col = tui_text( 21, 0, YELLOW_RED, "Save how many bytes from this address (hex)? " );
        tui_hex( 21, col, hex_blink(), save_len, 8 );
    }
    else if( confirming ) {

        if( pending.space == SNAP_PCI_LIST ) {

            tui_text( 21, 0, YELLOW_RED, "There are saved files. Enter replaces them, any other key does not." );
            return;
        }
        file_name( &pending, name );
        col = tui_text( 21, 0, YELLOW_RED, name );
        tui_text( 21, col, YELLOW_RED, " exists. Enter replaces it, any other key does not." );
    }
    else if( was ) {

        col = tui_text( 21, 0, CYAN_BLUE, "Compared with " );
        col = tui_text( 21, col, CYAN_BLUE, from_ram ? "the copy in memory" : old_name );
        if( hal_get( was + at, hex_edit.width ) != hal_get( now + at, hex_edit.width ) ) {

            col = tui_text( 21, col, CYAN_BLUE, ", at the cursor it was " );
            tui_hex( 21, col, CHANGED, hal_get( was + at, hex_edit.width ), hex_edit.width * 2 );
        }
    }
}
