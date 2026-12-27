/*
 * DFDK - Denir Firmware Debug Kit
 * File: screen_msr.c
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
 * The MSRs of one CPU: 16 numbers from any on, or a list of the well-known
 * ones.
 *
 * 單一 CPU 的 MSR：從任意編號起的 16 個，或常用 MSR 清單。
 */
#include "hal.h"
#include "dfdk.h"


#define ROWS            16
/*
 * every access may interrupt another CPU
 * 每次存取都可能中斷另一個 CPU，因此降低更新頻率
 */
#define REFRESH_FRAMES  64


static const struct {

    uint32_t    idx;
    const char  *name;

} known[] = {

    { 0x00000010, "IA32_TIME_STAMP_COUNTER" },
    { 0x00000017, "IA32_PLATFORM_ID" },
    { 0x0000001b, "IA32_APIC_BASE" },
    { 0x00000034, "MSR_SMI_COUNT" },
    { 0x00000035, "MSR_CORE_THREAD_COUNT" },
    { 0x0000003a, "IA32_FEATURE_CONTROL" },
    { 0x0000003b, "IA32_TSC_ADJUST" },
    { 0x00000048, "IA32_SPEC_CTRL" },
    { 0x0000008b, "IA32_BIOS_SIGN_ID (microcode)" },
    { 0x0000009b, "IA32_SMM_MONITOR_CTL" },
    { 0x000000ce, "MSR_PLATFORM_INFO" },
    { 0x000000cf, "IA32_CORE_CAPABILITIES" },
    { 0x000000e1, "IA32_UMWAIT_CONTROL" },
    { 0x000000e2, "MSR_PKG_CST_CONFIG_CONTROL" },
    { 0x000000e7, "IA32_MPERF" },
    { 0x000000e8, "IA32_APERF" },
    { 0x000000fe, "IA32_MTRRCAP" },
    { 0x0000010a, "IA32_ARCH_CAPABILITIES" },
    { 0x00000122, "IA32_TSX_CTRL" },
    { 0x00000123, "IA32_MCU_OPT_CTRL" },
    { 0x0000013a, "MSR_BOOT_GUARD_SACM_INFO" },
    { 0x0000013c, "MSR_FEATURE_CONFIG" },
    { 0x00000174, "IA32_SYSENTER_CS" },
    { 0x00000175, "IA32_SYSENTER_ESP" },
    { 0x00000176, "IA32_SYSENTER_EIP" },
    { 0x00000179, "IA32_MCG_CAP" },
    { 0x0000017a, "IA32_MCG_STATUS" },
    { 0x00000198, "IA32_PERF_STATUS" },
    { 0x00000199, "IA32_PERF_CTL" },
    { 0x0000019a, "IA32_CLOCK_MODULATION" },
    { 0x0000019b, "IA32_THERM_INTERRUPT" },
    { 0x0000019c, "IA32_THERM_STATUS" },
    { 0x000001a0, "IA32_MISC_ENABLE" },
    { 0x000001a2, "MSR_TEMPERATURE_TARGET" },
    { 0x000001a4, "MSR_MISC_FEATURE_CONTROL" },
    { 0x000001ad, "MSR_TURBO_RATIO_LIMIT" },
    { 0x000001b0, "IA32_ENERGY_PERF_BIAS" },
    { 0x000001b1, "IA32_PACKAGE_THERM_STATUS" },
    { 0x000001d9, "IA32_DEBUGCTL" },
    { 0x000001f2, "IA32_SMRR_PHYSBASE" },
    { 0x000001f3, "IA32_SMRR_PHYSMASK" },
    { 0x000001fc, "MSR_POWER_CTL" },
    { 0x00000200, "IA32_MTRR_PHYSBASE0" },
    { 0x00000201, "IA32_MTRR_PHYSMASK0" },
    { 0x00000202, "IA32_MTRR_PHYSBASE1" },
    { 0x00000203, "IA32_MTRR_PHYSMASK1" },
    { 0x00000204, "IA32_MTRR_PHYSBASE2" },
    { 0x00000205, "IA32_MTRR_PHYSMASK2" },
    { 0x00000206, "IA32_MTRR_PHYSBASE3" },
    { 0x00000207, "IA32_MTRR_PHYSMASK3" },
    { 0x00000208, "IA32_MTRR_PHYSBASE4" },
    { 0x00000209, "IA32_MTRR_PHYSMASK4" },
    { 0x0000020a, "IA32_MTRR_PHYSBASE5" },
    { 0x0000020b, "IA32_MTRR_PHYSMASK5" },
    { 0x0000020c, "IA32_MTRR_PHYSBASE6" },
    { 0x0000020d, "IA32_MTRR_PHYSMASK6" },
    { 0x0000020e, "IA32_MTRR_PHYSBASE7" },
    { 0x0000020f, "IA32_MTRR_PHYSMASK7" },
    { 0x00000250, "IA32_MTRR_FIX64K_00000" },
    { 0x00000258, "IA32_MTRR_FIX16K_80000" },
    { 0x00000259, "IA32_MTRR_FIX16K_A0000" },
    { 0x00000268, "IA32_MTRR_FIX4K_C0000" },
    { 0x00000269, "IA32_MTRR_FIX4K_C8000" },
    { 0x0000026a, "IA32_MTRR_FIX4K_D0000" },
    { 0x0000026b, "IA32_MTRR_FIX4K_D8000" },
    { 0x0000026c, "IA32_MTRR_FIX4K_E0000" },
    { 0x0000026d, "IA32_MTRR_FIX4K_E8000" },
    { 0x0000026e, "IA32_MTRR_FIX4K_F0000" },
    { 0x0000026f, "IA32_MTRR_FIX4K_F8000" },
    { 0x00000277, "IA32_PAT" },
    { 0x000002ff, "IA32_MTRR_DEF_TYPE" },
    { 0x00000480, "IA32_VMX_BASIC" },
    { 0x00000606, "MSR_RAPL_POWER_UNIT" },
    { 0x00000610, "MSR_PKG_POWER_LIMIT" },
    { 0x00000611, "MSR_PKG_ENERGY_STATUS" },
    { 0x00000614, "MSR_PKG_POWER_INFO" },
    { 0x00000770, "IA32_PM_ENABLE" },
    { 0x00000771, "IA32_HWP_CAPABILITIES" },
    { 0x00000774, "IA32_HWP_REQUEST" },
    { 0x00000982, "IA32_TME_ACTIVATE" },
    { 0x00000c80, "IA32_DEBUG_INTERFACE" },
    { 0x00000da0, "IA32_XSS" },
    { 0xc0000080, "IA32_EFER" },
    { 0xc0000081, "IA32_STAR" },
    { 0xc0000082, "IA32_LSTAR" },
    { 0xc0000084, "IA32_FMASK" },
    { 0xc0000100, "IA32_FS_BASE" },
    { 0xc0000101, "IA32_GS_BASE" },
    { 0xc0000102, "IA32_KERNEL_GS_BASE" },
    { 0xc0000103, "IA32_TSC_AUX" },
    { 0xc0010010, "AMD SYSCFG" },
    { 0xc0010015, "AMD HWCR" },
    { 0xc001001a, "AMD TOP_MEM" },
    { 0xc001001d, "AMD TOP_MEM2" },
    { 0xc0010114, "AMD VM_CR" },
    { 0xc0011029, "AMD DE_CFG" }
};

#define KNOWN           (int)(sizeof( known ) / sizeof( known[ 0 ] ))


/*
 * One line on the screen, and one entry in a saved file
 * 畫面上的一行，同時也是存檔中的一筆
 */
typedef struct {

    uint32_t    idx;
    uint32_t    valid;
    uint64_t    value;

} Entry;

static Entry rows[ ROWS ];
static uint64_t base;               /* first MSR on the screen / 畫面上的第一個 MSR */
static int addr_input;              /* see hex_address() / 請見 hex_address() */
static int only_known, top;         /* the list of known MSRs / 已知 MSR 的清單 */
static int row, cpu;
static int digits;                  /* typed of a new value / 新值已輸入的位數 */
static uint64_t typed;
static int stale;                   /* frames until refresh / 距離下次更新的畫面數 */

static Entry saved[ KNOWN ];
static int comparing;


/*
 * The name of a known MSR, or an empty text.
 * 已知 MSR 的名稱，未知則為空字串。
 */
static const char *name_of( uint32_t idx ) {

    int i;

    for( i = 0 ; i < KNOWN ; i++ ) {

        if( known[ i ].idx == idx ) {

            return known[ i ].name;
        }
    }

    return "";
}


/*
 * The saved entry of an MSR. NULL if there is none, or if nothing is being
 * compared.
 *
 * 某個 MSR 的存檔內容。沒有存檔或未進行比較時為 NULL。
 */
static const Entry *old_entry( uint32_t idx ) {

    int i;

    for( i = 0 ; comparing && (i < KNOWN) ; i++ ) {

        if( saved[ i ].idx == idx ) {

            return &saved[ i ];
        }
    }

    return NULL;
}


/*
 * Whether an entry changed: another value, or readable in only one of the
 * two.
 *
 * 判斷項目是否改變：數值不同，或只有其中一方能讀取。
 */
static int differs( const Entry *now, const Entry *old ) {

    return old && ((now->valid != old->valid) || (now->valid && (now->value != old->value)));
}


/*
 * Reads one MSR, and remembers whether that was possible.
 * 讀取一個 MSR，並記錄是否成功。
 */
static void read_entry( Entry *e, uint32_t idx ) {

    e->idx = idx;
    e->valid = !hal_msr_read( cpu, idx, &e->value );
    if( !e->valid ) {

        e->value = 0;
    }
}


/*
 * The number of the MSR on a line of the screen.
 * 畫面上某一行對應的 MSR 編號。
 */
static uint32_t row_index( int i ) {

    return only_known ? known[ top + i ].idx : (uint32_t)base + i;
}


/*
 * Called when the screen is chosen: asks for a number.
 * 選擇此畫面時呼叫：要求輸入編號。
 */
void msr_enter( void ) {

    only_known = 0;
    addr_input = 1;
    row = 0;
    digits = 0;
    stale = 0;
}


/*
 * Called before another screen is chosen: drops what was not confirmed.
 * 切換到其他畫面之前呼叫：捨棄尚未確認的輸入。
 */
void msr_leave( void ) {

    if( addr_input ) {

        hex_address( HKEY_ESC, &base, &addr_input );
    }
    digits = 0;
}


/*
 * Moves the cursor by some lines, and scrolls at the borders.
 * 將游標移動數行，並在邊界處捲動。
 */
static void move( int by ) {

    if( only_known ) {

        top += by;
        if( top > (KNOWN - ROWS) ) {

            top = KNOWN - ROWS;
        }
        if( top < 0 ) {

            top = 0;
        }
    }
    else {

        base = (uint32_t)(base + by);
    }
    stale = 0;
}


/*
 * Input of a new value of up to 64 bits. Enter writes it.
 * 輸入最長 64 位元的新值，按 Enter 寫入。
 */
static void value_key( int key ) {

    int cpus = hal_cpu_count(), digit = hex_digit( key );

    if( digit >= 0 ) {

        typed = digits ? (typed << 4) | digit : (uint64_t)digit;
        digits += (digits < 16);
        return;
    }

    if( digits && (key == HKEY_BACKSPACE) ) {

        typed >>= 4;
        digits--;
        return;
    }

    if( digits && (key == HKEY_ENTER) ) {

        if( hal_msr_write( cpu, row_index( row ), typed ) ) {

            dfdk_message( "Not written: the CPU or the system refuses it" );
        }
        digits = 0;
        stale = 0;
        return;
    }

    if( key != HKEY_NONE ) {

        digits = 0;
    }

    switch( key ) {

        case HKEY_UP:       if( row ) row--; else move( -1 );                   break;
        case HKEY_DOWN:     if( row < (ROWS - 1) ) row++; else move( 1 );       break;
        case HKEY_PGUP:     move( -ROWS );                                      break;
        case HKEY_PGDN:     move( ROWS );                                       break;
        case '[':           cpu = (cpu + cpus - 1) % cpus;      stale = 0;      break;
        case ']':           cpu = (cpu + 1) % cpus;             stale = 0;      break;
        case 'l':
        case 'L':           only_known = !only_known;           stale = 0;      break;
    }
}


/*
 * One frame of MSRs. Nonzero if the HAL failed.
 * 繪製一次 MSR 畫面。HAL 失敗時傳回非零。
 */
int msr_screen( int key ) {

    const Entry *old;
    int i, col, attr;

    if( !(hal_caps() & HAL_CAP_MSR) || (hal_cpu_count() < 1) ) {

        tui_text( 10, 22, WHITE_BLUE, "This system gives no access to MSRs" );
        return 0;
    }

    if( addr_input ) {

        if( (key == 'l') || (key == 'L') ) {

            msr_leave();
            only_known = 1;
        }
        else {

            hex_address( key, &base, &addr_input );
        }
        base &= 0xffffffff;
        key = HKEY_NONE;
        stale = 0;
    }
    else {

        value_key( key );
    }

    tui_text( 4, 1, RED_BLUE, "MSR       Value              Name" );

    if( !addr_input && (--stale < 0) ) {

        for( i = 0 ; i < ROWS ; i++ ) {

            read_entry( &rows[ i ], row_index( i ) );
        }
        stale = REFRESH_FRAMES;
    }

    for( i = 0 ; (i < ROWS) && !addr_input ; i++ ) {

        old = old_entry( rows[ i ].idx );
        attr = differs( &rows[ i ], old ) ? CHANGED : rows[ i ].value ? YELLOW_BLUE : WHITE_BLUE;
        if( i == row ) {

            attr = digits ? hex_blink() : BLACK_YELLOW;
        }

        tui_hex( 5 + i, 1, RED_BLUE, rows[ i ].idx, 8 );
        if( rows[ i ].valid || (digits && (i == row)) ) {

            col = tui_hex( 5 + i, 11, attr, ((i == row) && digits ? typed : rows[ i ].value) >> 32, 8 );
            col = tui_text( 5 + i, col, attr, " " );
            tui_hex( 5 + i, col, attr, (i == row) && digits ? typed : rows[ i ].value, 8 );
        }
        else {

            tui_text( 5 + i, 11, attr, "-------- --------" );
        }
        col = tui_text( 5 + i, 30, CYAN_BLUE, name_of( rows[ i ].idx ) );

        if( differs( &rows[ i ], old ) ) {

            tui_text( 5 + i, 61, CYAN_BLUE, old->valid ? "was" : "was --------" );
            if( old->valid ) {

                // The half that is different, or the lower one
                // 標示有差異的那一半，沒有則為低半部
                tui_hex( 5 + i, 65, CHANGED, (uint32_t)old->value, 8 );
                if( (old->value >> 32) != (rows[ i ].value >> 32) ) {

                    tui_hex( 5 + i, 61, CHANGED, old->value, 16 );
                }
            }
        }
    }

    col = tui_text( 22, 0, WHITE_BLUE, "Type: MSR    Address: " );
    col = tui_hex( 22, col, addr_input ? hex_blink() : WHITE_BLUE, addr_input ? base : row_index( row ), 8 );
    tui_text( 22, col, WHITE_BLUE, "h" );
    col = tui_text( 22, 40, CYAN_BLUE, "[ ] CPU: " );
    col = tui_dec( 22, col, CYAN_BLUE, cpu );
    tui_text( 22, 56, CYAN_BLUE, only_known ? "(L)ist: known" : "(L)ist: all" );

    snap_view( addr_input ? SNAP_NONE : SNAP_MSR, 0, 0, 0, 0, 0 );
    snap_draw( NULL, NULL );
    return 0;
}


/*
 * By name, in the list of the known ones
 * 依名稱，在已知 MSR 的清單中搜尋
 */
int msr_find( void ) {

    int i, at = only_known ? top + row : -1;

    for( i = 1 ; i <= KNOWN ; i++ ) {

        if( find_in( known[ (at + i) % KNOWN ].name ) ) {

            only_known = 1;
            list_goto( (at + i) % KNOWN, KNOWN, ROWS, &top, &row );
            stale = 0;
            return 1;
        }
    }

    return 0;
}


/*
 * Saving and comparing, of the known MSRs of this CPU
 * 存檔與比較目前 CPU 的已知 MSR
 */
void msr_file_name( char *name ) {

    name = text_add( name, "CPU" );
    name = text_dec( name, cpu );
    text_add( name, ".MSR" );
}


/*
 * Saves the known MSRs of this CPU, 16 bytes each.
 * 儲存目前 CPU 的已知 MSR，每筆 16 位元組。
 */
void msr_save( const char *name ) {

    static Entry now[ KNOWN ];
    int i;

    for( i = 0 ; i < KNOWN ; i++ ) {

        read_entry( &now[ i ], known[ i ].idx );
    }

    hal_notice();
    if( sys_write_file( name, 0, now, sizeof( now ) ) ) {

        dfdk_message( "Cannot write the file" );
        return;
    }
    dfdk_message( "Saved the known MSRs of this CPU" );
}


/*
 * Loads a saved file and marks what is different.
 * 載入存檔並標示不同之處。
 */
void msr_compare( const char *name ) {

    static char text[ 80 ];
    Entry now;
    char *p = text;
    int i, count = 0;
    long len;

    if( comparing ) {

        comparing = 0;
        return;
    }

    len = sys_read_file( name, 0, saved, sizeof( saved ) );
    if( len <= 0 ) {

        dfdk_message( "Nothing saved yet to compare with, S saves" );
        return;
    }
    for( i = len / sizeof( Entry ) ; i < KNOWN ; i++ ) {

        // From a version that knew less
        // 由已知 MSR 較少的舊版本產生
        saved[ i ].idx = 0xffffffff;
    }

    comparing = 1;
    for( i = 0 ; i < KNOWN ; i++ ) {

        read_entry( &now, known[ i ].idx );
        count += differs( &now, old_entry( now.idx ) );
    }

    only_known = 1;
    top = 0;
    row = 0;
    stale = 0;

    p = text_dec( p, count );
    p = text_add( p, " MSRs differ from " );
    p = text_add( p, name );
    text_add( p, ". (N)ext, X ends it." );
    dfdk_message( text );
}


/*
 * Goes to the next MSR that is different.
 * 跳到下一個不同的 MSR。
 */
void msr_next( void ) {

    Entry now;
    int i, at = top + row;

    if( !comparing || !only_known ) {

        return;
    }

    for( i = 0 ; i < KNOWN ; i++ ) {

        at = (at + 1) % KNOWN;
        read_entry( &now, known[ at ].idx );
        if( differs( &now, old_entry( now.idx ) ) ) {

            top = (at > (KNOWN - ROWS)) ? KNOWN - ROWS : at;
            row = at - top;
            stale = 0;
            return;
        }
    }

    dfdk_message( "No differences" );
}
