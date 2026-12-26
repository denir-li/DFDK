/*
 * DFDK - Denir Firmware Debug Kit
 * File: format.c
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
 * A small printf, as there is no libc on all platforms
 */
#include "hal.h"
#include "dfdk.h"


typedef struct {

    char        *to;
    uint32_t    len, max;

} Sink;


static void sink_char( Sink *s, char ch ) {

    // Always room for the end
    if( (s->len + 1) < s->max ) {

        s->to[ s->len++ ] = ch;
    }
}


/*
 * %3$c is argument 3. Used for characters and strings only. The arguments
 * before it can be skipped as the text says what they are.
 */
static void numbered( Sink *s, const char *all, int wanted, va_list args ) {

    const char *f, *text = "";
    int n, ch = 0, is_text = 0;

    for( n = 1 ; n <= wanted ; n++ ) {

        for( f = all ; *f && ((f[ 0 ] != '%') || (f[ 1 ] != ('0' + n)) || (f[ 2 ] != '$')) ; f++ );
        if( !*f ) {

            return;
        }

        is_text = (f[ 3 ] == 's');
        if( is_text ) {

            text = va_arg( args, const char * );
        }
        else {

            ch = va_arg( args, int );
        }
    }

    if( !is_text ) {

        sink_char( s, ch );
        return;
    }
    while( *text ) {

        sink_char( s, *text++ );
    }
}


/* Only what is used: %c %s %d %u %x %g with width, 0, # and the sizes h, l, ll */
static void format( Sink *s, const char *f, va_list args ) {

    char digits[ 24 ], pad;
    const char *all = f, *text;
    int n, width, longs, base, negative, prefix;
    uint64_t value;

    for( ; *f ; f++ ) {

        if( *f != '%' ) {

            sink_char( s, *f );
            continue;
        }

        if( (f[ 1 ] >= '1') && (f[ 1 ] <= '9') && (f[ 2 ] == '$') ) {

            va_list again;

            va_copy( again, args );
            numbered( s, all, f[ 1 ] - '0', again );
            va_end( again );
            f += 3;
            continue;
        }

        pad = ' ';
        prefix = 0;
        for( f++ ; (*f == '0') || (*f == '#') ; f++ ) {

            if( *f == '0' ) {

                pad = '0';
            }
            else {

                prefix = 1;
            }
        }

        width = 0;
        if( *f == '*' ) {

            width = va_arg( args, int );
            f++;
        }
        for( ; (*f >= '0') && (*f <= '9') ; f++ ) {

            width = width * 10 + *f - '0';
        }

        for( longs = 0 ; (*f == 'l') || (*f == 'h') ; f++ ) {

            longs += (*f == 'l');
        }

        negative = 0;
        base = 10;
        value = 0;

        switch( *f ) {

            case 'c':
                sink_char( s, va_arg( args, int ) );
                continue;

            case 's':
                text = va_arg( args, const char * );
                for( n = text_length( text ) ; n < width ; n++ ) {

                    sink_char( s, ' ' );
                }
                while( *text ) {

                    sink_char( s, *text++ );
                }
                continue;

            case 'g': {

                // Small and positive, with up to three decimals
                uint32_t thousandths = (uint32_t)(va_arg( args, double ) * 1000 + 0.5);
                int divisor = 100;

                text_dec( digits, thousandths / 1000 );
                for( text = digits ; *text ; text++ ) {

                    sink_char( s, *text );
                }
                thousandths %= 1000;
                if( thousandths ) {

                    sink_char( s, '.' );
                }
                for( ; thousandths ; thousandths %= divisor, divisor /= 10 ) {

                    sink_char( s, '0' + thousandths / divisor );
                    if( divisor == 1 ) {

                        break;
                    }
                }
                continue;
            }

            case 'd':
                if( longs > 1 ) {

                    value = va_arg( args, long long );
                }
                else {

                    value = (long long)((longs == 1) ? va_arg( args, long ) : va_arg( args, int ));
                }
                if( (long long)value < 0 ) {

                    negative = 1;
                    value = 0 - value;
                }
                break;

            case 'x':
                base = 16;
                /* fall through */

            case 'u':
                value = (longs > 1) ? va_arg( args, unsigned long long )
                      : (longs == 1) ? va_arg( args, unsigned long ) : va_arg( args, unsigned int );
                break;

            default:
                sink_char( s, *f );
                continue;
        }

        prefix = prefix && value;
        n = 0;
        do {

            if( base == 16 ) {

                digits[ n++ ] = "0123456789abcdef"[ value & 0x0f ];
                value >>= 4;
            }
            else {

                // 64-bit division by hand, a 32-bit program without libgcc has none
                uint32_t rest = 0;
                int bit;

                for( bit = 63 ; bit >= 0 ; bit-- ) {

                    rest = (rest << 1) | ((value >> bit) & 1);
                    value &= ~((uint64_t)1 << bit);
                    if( rest >= 10 ) {

                        rest -= 10;
                        value |= (uint64_t)1 << bit;
                    }
                }
                digits[ n++ ] = '0' + rest;
            }

        } while( value );

        width -= n + negative + prefix * 2;
        if( pad == ' ' ) {

            for( ; width > 0 ; width-- ) {

                sink_char( s, ' ' );
            }
        }
        if( negative ) {

            sink_char( s, '-' );
        }
        if( prefix ) {

            sink_char( s, '0' );
            sink_char( s, 'x' );
        }
        for( ; width > 0 ; width-- ) {

            sink_char( s, '0' );
        }
        while( n ) {

            sink_char( s, digits[ --n ] );
        }
    }
}


/*
 * Adds to the text at to[ len ], at most up to max with the 0 at the end.
 * Returns the new length.
 */
uint32_t text_format( char *to, uint32_t len, uint32_t max, const char *f, va_list args ) {

    Sink s = { to, len, max };

    format( &s, f, args );
    to[ s.len ] = 0;
    return s.len;
}


/* Returns the length */
int print_to( char *to, uint32_t max, const char *f, ... ) {

    uint32_t len;
    va_list args;

    va_start( args, f );
    len = text_format( to, 0, max, f, args );
    va_end( args );
    return len;
}
