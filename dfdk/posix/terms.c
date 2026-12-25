/*
 * DFDK - Denir Firmware Debug Kit
 * File: posix/terms.c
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
 * make EMBED=1: terminal descriptions inside the program. ncurses reads them
 * from the system even if it is linked statically, but rescue systems and
 * initramfs images may have none.
 *
 * Not for FreeBSD: its ncurses ignores the environment when run by root, but
 * the base system always has the descriptions.
 */
#include <stdlib.h>
#include <string.h>

#include <curses.h>
#include <term.h>

#include "posix.h"


static const struct {

    const char *name;
    const char *info;       /* as accepted in TERMINFO by ncurses 6.1 */

} terms[] = {

#include "terms.h"
};

#define TERMS       (int)(sizeof( terms ) / sizeof( terms[ 0 ] ))


void posix_find_terminal( void ) {

    const char *name = getenv( "TERM" );
    int i, status;

    if( !name || !*name ) {

        name = "linux";
        setenv( "TERM", name, 1 );
    }

    if( setupterm( NULL, 1, &status ) == OK ) {

        return;
    }

    for( i = 0 ; (i < TERMS) && strcmp( terms[ i ].name, name ) ; i++ ) {

    }

    // Nearly every other terminal understands the first one, xterm
    i %= TERMS;
    setenv( "TERM", terms[ i ].name, 1 );
    setenv( "TERMINFO", terms[ i ].info, 1 );
}
