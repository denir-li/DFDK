/*
 * DFDK - Denir Firmware Debug Kit
 * File: snapshot.c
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
/*
 * S saves what is on the screen to a file, X compares it with that file and
 * N goes to the next difference. The files are plain copies of the bytes, in
 * the current directory. Their names are made from the address, and short
 * enough for DOS.
 */
#include "hal.h"
#include "dfdk.h"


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
static char old_name[ 64 ];
static int comparing, from_ram;

/* The last copy, if there is no file system */
static uint8_t ram[ RAM_SIZE ];
static SnapRegion ram_region;

static int list_comparing;              /* which list, or 0 */
static char text[ 160 ];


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

        case SNAP_BUFFER:
            buf_file_name( name );
            break;

        case SNAP_TEXT:
            text_file_name( r, name );
            break;

        case SNAP_INDEX:
            index_file_name( r, name );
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
        case SNAP_BUFFER:
            buf_read( off, buf );
            return 0;
        case SNAP_TEXT:
            text_read( off, buf );
            return 0;
        case SNAP_INDEX:
            return index_read_page( r->start, r->dev, buf );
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
    char name[ 64 ];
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

            // The copy in memory is for comparing, which a text is not made for
            if( off || (r->len > RAM_SIZE) || (r->space == SNAP_TEXT) ) {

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

    // A variable can have another length than before
    if( r->space == SNAP_BUFFER ) {

        differ += (r->len > off) ? r->len - off : 0;
    }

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
int snap_space( void ) {

    return view.space;
}


/* The cursor in the region on the screen */
static uint32_t cursor_offset( void ) {

    switch( view.space ) {

        case SNAP_PCI:      return pci_offset();
        case SNAP_BUFFER:   return buf_offset();
        default:            return hex_cursor();
    }
}


/* Shows a place in a region, with the cursor on it */
static void go_to( const SnapRegion *r, uint32_t off ) {

    uint32_t page = off & ~(uint32_t)(HAL_PAGE_SIZE - 1);

    switch( r->space ) {

        case SNAP_PCI:      pci_goto( page / HAL_PAGE_SIZE );   break;
        case SNAP_MEM:      mem_goto( r->start + page );        break;
        case SNAP_IO:       io_goto( r->start + page );         break;
        case SNAP_BUFFER:   buf_goto( page );                   break;
    }

    off -= page;
    hex_edit.row = off / DFDK_BYTE_PER_LINE;
    hex_edit.col = off % DFDK_BYTE_PER_LINE;
}


/*
 * Finds bytes from the cursor on. Text is given in lower case and matches in
 * any case. Memory is searched for a while at a time, the rest is small.
 */
#define FIND_LEN    0x1000000

void snap_find( const uint8_t *bytes, int n, int any_case ) {

    static uint8_t pages[ 2 * HAL_PAGE_SIZE ];
    static uint64_t found_at = ~(uint64_t)0;
    SnapRegion r = view;
    uint32_t from = cursor_offset(), at, off, end;
    uint8_t ch;
    int i, passes, next;

    if( r.space == SNAP_MEM ) {

        // Up to 4GB, or from there on
        r.len = FIND_LEN;
        if( (r.start < 0x100000000ull) && ((r.start + r.len) > 0x100000000ull) ) {

            r.len = 0x100000000ull - r.start;
        }
    }

    // Not the same place again
    if( (r.start + from) == found_at ) {

        from++;
    }

    // To the end, and on the other screens again from the beginning
    for( passes = (r.space == SNAP_MEM) ? 1 : 2, at = from, end = r.len ; passes ; passes--, end = at, at = 0 ) {

        for( off = ~(uint32_t)0 ; (at < end) && ((at + n) <= r.len) ; at++ ) {

            if( (off == ~(uint32_t)0) || ((at - off) >= HAL_PAGE_SIZE) ) {

                // The next page becomes the current one
                next = (off != ~(uint32_t)0);
                off = at & ~(uint32_t)(HAL_PAGE_SIZE - 1);
                for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

                    pages[ i ] = next ? pages[ HAL_PAGE_SIZE + i ] : 0xff;
                    pages[ HAL_PAGE_SIZE + i ] = 0xff;
                }
                if( (!next && read_page( &r, off, pages ))
                    || (((off + HAL_PAGE_SIZE) < r.len) && read_page( &r, off + HAL_PAGE_SIZE, pages + HAL_PAGE_SIZE )) ) {

                    return;
                }
                if( off && progress( "Searching ", off, r.len ) ) {

                    go_to( &r, off );
                    return;
                }
            }

            for( i = 0 ; i < n ; i++ ) {

                ch = pages[ at - off + i ];
                if( any_case && (ch >= 'A') && (ch <= 'Z') ) {

                    ch += 'a' - 'A';
                }
                if( ch != bytes[ i ] ) {

                    break;
                }
            }

            if( i == n ) {

                found_at = r.start + at;
                go_to( &r, at );
                return;
            }
        }
        at = from;
    }

    if( r.space != SNAP_MEM ) {

        dfdk_message( "Not found" );
        return;
    }

    go_to( &r, r.len );
    dfdk_message( "Not found up to here. / and Enter go on." );
}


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

    at = view.start - old.start + cursor_offset();
    first = at + hex_edit.width;
    if( ((view.start < old.start) || (at >= old.len)) ) {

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

                go_to( &old, off + i );
                return;
            }
        }

        if( progress( "Searching ", n * HAL_PAGE_SIZE, old.len ) ) {

            return;
        }
    }

    dfdk_message( "No other differences" );
}


/*
 * All PCI devices or all UEFI variables, one file for each
 */
static int list_region( int space, int i, SnapRegion *r ) {

    return (space == SNAP_VAR_LIST) ? var_region( i, r ) : pci_region( i, r );
}


static int is_list( int space ) {

    return (space == SNAP_PCI_LIST) || (space == SNAP_VAR_LIST);
}


static void save_all( int space ) {

    SnapRegion r;
    char *p = text;
    int i, result = SAVED;

    for( i = 0 ; list_region( space, i, &r ) && (result == SAVED) ; i++ ) {

        result = save( &r );
    }

    if( result != SAVED ) {

        dfdk_message( "Cannot write the files" );
        return;
    }

    p = text_add( p, "Saved " );
    p = text_dec( p, i );
    text_add( p, (space == SNAP_VAR_LIST) ? " variables, one file each" : " devices, one file each" );
    dfdk_message( text );
}


static void compare_all( int space ) {

    SnapRegion r;
    char *p = text;
    long differ;
    int i, changed = 0, missing = 0;

    list_comparing = (list_comparing == space) ? 0 : space;
    comparing = 0;

    for( i = 0 ; list_region( space, i, &r ) ; i++ ) {

        differ = list_comparing ? compare( &r ) : 0;
        changed += (differ > 0);
        missing += (differ < 0);

        if( space == SNAP_VAR_LIST ) {

            var_mark( i, (differ < 0) ? 2 : differ > 0 );
        }
        else {

            pci_mark( i, differ > 0 );
        }
    }

    if( !list_comparing ) {

        return;
    }

    if( i && (missing == i) ) {

        list_comparing = 0;
        for( i = 0 ; (space == SNAP_VAR_LIST) && var_region( i, &r ) ; i++ ) {

            var_mark( i, 0 );
        }
        dfdk_message( "Nothing saved yet to compare with, S saves" );
        return;
    }

    p = text_dec( p, changed );
    p = text_add( p, (space == SNAP_VAR_LIST) ? " variables differ" : " devices differ" );
    if( missing ) {

        p = text_add( p, ", " );
        p = text_dec( p, missing );
        p = text_add( p, " not saved" );
    }
    text_add( p, ". Enter shows the differences, X ends it." );
    dfdk_message( text );
}


/* An entry was chosen in the list */
void snap_device( void ) {

    int list = (view.space == SNAP_BUFFER) ? SNAP_VAR_LIST : SNAP_PCI_LIST;

    comparing = (list_comparing == list) && (compare( &view ) >= 0);
}


/*
 * Keys
 */
static void do_save( void ) {

    char name[ 64 ], *p = text;
    int result;

    file_name( &pending, name );

    if( is_list( pending.space ) ) {

        save_all( pending.space );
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
            dfdk_message( text );
            break;

        case SAVED_IN_RAM:
            dfdk_message( "No files here. Kept in memory, X compares with it." );
            break;

        case NOT_SAVED:
            dfdk_message( (pending.space == SNAP_TEXT) ? "Cannot write the file" : "Not or not completely saved" );
            break;

        default:
            dfdk_message( "Cannot read this" );
    }
}


static void confirm_save( uint32_t len ) {

    SnapRegion r = view;
    char name[ 64 ];
    uint8_t byte;

    pending = view;
    pending.len = len;

    if( is_list( r.space ) && !list_region( r.space, 0, &r ) ) {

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
        dfdk_message( "1 to 10000000h bytes are possible" );
        return;
    }
    confirm_save( save_len );
}


void snap_key( int key ) {

    long differ;
    char *p = text;

    if( (view.space == SNAP_NONE) || (view.space == SNAP_TABLES) ) {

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
            if( view.space == SNAP_TEXT ) {

                dfdk_message( (view.bus < 0) ? "Text cannot be compared here" : "Compare the registers instead: L, then X" );
                return;
            }
            if( is_list( view.space ) ) {

                compare_all( view.space );
                return;
            }
            if( view.space == SNAP_MSR ) {

                char name[ 64 ];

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

                dfdk_message( "Nothing saved yet from this address to compare with, S saves" );
                return;
            }
            p = text_dec( p, differ );
            p = text_add( p, " bytes differ from " );
            p = text_add( p, from_ram ? "the copy in memory" : old_name );
            text_add( p, ". (N)ext, X ends it." );
            dfdk_message( text );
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

    char name[ 64 ];
    int col, at = hex_cursor();

    if( asking ) {

        col = tui_text( 21, 0, YELLOW_RED, "Save how many bytes from this address (hex)? " );
        tui_hex( 21, col, hex_blink(), save_len, 8 );
    }
    else if( confirming ) {

        if( is_list( pending.space ) ) {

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
