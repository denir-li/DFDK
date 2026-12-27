/*
 * DFDK - Denir Firmware Debug Kit
 * File: linux/hal.c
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
 * Linux: through the dfdd driver if it is loaded, else through what the
 * kernel offers to root (direct.c). Ports are accessed directly if the kernel
 * grants it, which it does not in lockdown mode (Secure Boot).
 *
 * Linux：已載入 dfdd 驅動程式時透過它存取，否則使用核心提供給 root 的介面（
 * direct.c）。核心允許時直接存取 I/O port，但在 lockdown 模式（Secure Boot）下
 * 不允許。
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/io.h>
#include <sys/ioctl.h>
#include <sys/uio.h>
#include <unistd.h>

#include "../../dfdd/dfdd.h"
#include "../hal.h"
#include "../posix/posix.h"
#include "../x86/x86.h"
#include "direct.h"


#define CMOS_ADDR_PORT      0x70
#define CMOS_DATA_PORT      0x71


const char *platform_device = DFDD_DEFAULT_PATH;
const char *const platform_pciids[] = { "/usr/share/misc/pci.ids", NULL };

static int dfdd = -1;       /* -1: not used / -1：未使用 */
static int ports;           /* this process may access I/O ports / 此程序可以直接存取 I/O port */


/*
 * Gets access to the hardware. Nonzero, after saying why, if that fails.
 * 取得硬體存取權。失敗時先說明原因，再傳回非零。
 */
int platform_open( const char *device ) {

    if( strcmp( device, "none" ) ) {

        dfdd = open( device, O_RDWR );

        // The driver is optional, unless asked for with -d
        // 驅動程式為選用，除非以 -d 指定
        if( (dfdd < 0) && ((device != platform_device) || ((errno != ENOENT) && (errno != ENXIO))) ) {

            fprintf( stderr, "Cannot open device %s: %s\n", device, strerror( errno ) );
            return 1;
        }
    }

    ports = !iopl( 3 );
    if( dfdd < 0 ) {

        if( !ports && geteuid() ) {

            fprintf( stderr, "Cannot access the hardware: must be run as root\n" );
            return 1;
        }
        direct_open();
    }

    return 0;
}


/*
 * Gives the access back.
 * 釋放硬體存取權。
 */
void platform_close( void ) {

    if( dfdd >= 0 ) {

        close( dfdd );
    }
    else {

        direct_close();
    }
}


/*
 * PCI and memory
 * PCI 與記憶體
 */

/*
 * One ioctl to the dfdd driver. Nonzero with errno set if it failed.
 * 對 dfdd 驅動程式送出一次 ioctl。失敗時傳回非零並設定 errno。
 */
static int command( unsigned long cmd, void *data ) {

    if( ioctl( dfdd, cmd, data ) ) {

        return posix_fail();
    }

    return 0;
}


/*
 * The commands for 1, 2 and 4 bytes follow each other
 * 1、2、4 位元組的命令編號相鄰
 */
static unsigned long sized( unsigned long cmd, int size ) {

    return cmd + (size >> 1);
}


/*
 * Which of the optional abilities this platform has.
 * 此平台具備哪些選用能力。
 */
unsigned int hal_caps( void ) {

    return HAL_CAP_PCIEXT | HAL_CAP_MEM64 | HAL_CAP_MSR | HAL_CAP_VARS;
}


/*
 * Reads 16 bits of the configuration space.
 * 讀取組態空間的 16 位元。
 */
int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    struct dfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = reg };

    if( dfdd < 0 ) {

        return direct_pci_read16( bus, dev, fun, reg, value );
    }

    if( command( DFDD_PCIE_READ_WORD, &d ) ) {

        return 1;
    }

    *value = d.buf;
    return 0;
}


/*
 * Writes one value to the configuration space, and no other bytes.
 * 將一個值寫入組態空間，不影響其他位元組。
 */
int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    struct dfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = reg, .buf = value };

    if( dfdd < 0 ) {

        return direct_pci_write( bus, dev, fun, reg, value, size );
    }

    return command( sized( DFDD_PCIE_WRITE_BYTE, size ), &d );
}


/*
 * Reads one of the 16 pages of 256 bytes.
 * 讀取 16 頁中的一頁，每頁 256 位元組。
 */
int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    struct dfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = page * HAL_PAGE_SIZE };

    if( dfdd < 0 ) {

        return direct_pci_read_page( bus, dev, fun, page, buf );
    }

    if( command( DFDD_PCIE_READ_256BYTE, &d ) ) {

        return 1;
    }

    memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
    return 0;
}


/*
 * Writes one value to physical memory with one access.
 * 以單次存取將一個值寫入實體記憶體。
 */
int hal_mem_write( uint64_t addr, uint32_t value, int size ) {

    struct dfdd_mem_t d = { .addr = addr, .buf = value };

    if( dfdd < 0 ) {

        return direct_mem_write( addr, value, size );
    }

    // An address that cannot be mapped reads as FF
    // 無法對應的位址讀取結果為 FF
    if( command( sized( DFDD_MEM_WRITE_BYTE, size ), &d ) ) {

        switch( errno ) {

            case EACCES:
                posix_notice( "Not written: the kernel keeps this page read only" );
                return 0;

            case EFAULT:
            case EINVAL:
            case ENOMEM:
                posix_notice( "Not written: this address cannot be mapped" );
                return 0;
        }
        return 1;
    }

    return 0;
}


/*
 * Reads 256 bytes of physical memory, size bytes at a time.
 * 讀取 256 位元組的實體記憶體，每次存取 size 位元組。
 */
int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    struct dfdd_mem_t d = { .addr = addr, .buf = size };

    if( dfdd < 0 ) {

        return direct_mem_read_page( addr, buf, size );
    }

    if( command( DFDD_MEM_READ_256BYTE, &d ) ) {

        return 1;
    }

    memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
    return 0;
}


/*
 * I/O ports and CMOS
 * I/O port 與 CMOS
 */

/*
 * Writes one I/O port.
 * 寫入一個 I/O port。
 */
int hal_io_write( uint16_t port, uint32_t value, int size ) {

    struct dfdd_io_t d = { .addr = port, .buf = value };

    if( dfdd >= 0 ) {

        return command( sized( DFDD_IO_WRITE_BYTE, size ), &d );
    }

    if( ports ) {

        x86_out( value, port, size );
    }
    else {

        posix_notice( "Not written: "POSIX_DENIED );
    }
    return 0;
}


/*
 * Reads one I/O port.
 * 讀取一個 I/O port。
 */
int hal_io_read( uint16_t port, uint32_t *value, int size ) {

    struct dfdd_io_t d = { .addr = port, .buf = 0xffffffffu >> (32 - size * 8) };
    int failed = 0;

    if( ports ) {

        *value = x86_in( port, size );
        return 0;
    }

    if( dfdd >= 0 ) {

        failed = command( sized( DFDD_IO_READ_BYTE, size ), &d );
    }
    else {

        posix_notice( "Not readable: "POSIX_DENIED );
    }
    *value = d.buf;
    return failed;
}


/*
 * Reads 256 bytes of I/O ports, size bytes at a time.
 * 讀取 256 位元組的 I/O port，每次存取 size 位元組。
 */
int hal_io_read_page( uint16_t port, uint8_t *buf, int size ) {

    struct dfdd_io_t d = { .addr = port, .buf = size };
    int i;

    if( dfdd >= 0 ) {

        if( command( DFDD_IO_READ_256BYTE, &d ) ) {

            return 1;
        }

        memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
        return 0;
    }

    if( !ports ) {

        posix_notice( "Not readable: "POSIX_DENIED );
    }

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += size ) {

        hal_put( buf + i, ports ? x86_in( port + i, size ) : 0xffffffff, size );
    }
    return 0;
}


/*
 * One byte of CMOS through ports 70h and 71h.
 * 透過 70h 與 71h 埠讀取 CMOS 的一個位元組。
 */
static uint8_t cmos_read8( uint8_t idx ) {

    struct dfdd_io_t d = { .addr = CMOS_DATA_PORT, .buf = 0xff };

    if( ports ) {

        x86_outb( idx, CMOS_ADDR_PORT );
        return x86_inb( CMOS_DATA_PORT );
    }

    hal_io_write( CMOS_ADDR_PORT, idx, 1 );
    command( DFDD_IO_READ_BYTE, &d );
    return d.buf;
}


/*
 * Writes one byte of CMOS.
 * 寫入 CMOS 的一個位元組。
 */
int hal_cmos_write8( uint8_t idx, uint8_t value ) {

    if( !ports && (dfdd < 0) ) {

        posix_notice( "Not written: "POSIX_DENIED );
        return 0;
    }

    if( ports ) {

        x86_outb( idx, CMOS_ADDR_PORT );
        x86_outb( value, CMOS_DATA_PORT );
        return 0;
    }

    return hal_io_write( CMOS_ADDR_PORT, idx, 1 ) || hal_io_write( CMOS_DATA_PORT, value, 1 );
}


/*
 * Reads all 256 bytes of CMOS.
 * 讀取 CMOS 全部的 256 位元組。
 */
int hal_cmos_read_page( uint8_t *buf ) {

    int i;

    if( !ports && (dfdd < 0) ) {

        posix_notice( "Not readable: "POSIX_DENIED );
        memset( buf, 0xff, HAL_PAGE_SIZE );
        return 0;
    }

    // The timer interrupt may use the index register too
    // 計時器中斷也可能使用 index 暫存器
    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        buf[ i ] = cmos_read8( i );
    }

    // Bit 7 of the index masks NMI, do not leave it set
    // index 的第 7 位元會遮罩 NMI，不可維持在設定狀態
    cmos_read8( 0x0d );
    return 0;
}


/* MSRs */

/*
 * How many CPUs can be chosen for MSRs.
 * 可供選擇以存取 MSR 的 CPU 數量。
 */
int hal_cpu_count( void ) {

    return sysconf( _SC_NPROCESSORS_CONF );
}


/*
 * Through dfdd, or the msr module of the kernel.
 * 透過 dfdd，或核心的 msr 模組。
 */
static int msr( int write, int cpu, uint32_t idx, uint64_t *value ) {

    struct dfdd_msr_t d = { .cpu = cpu, .idx = idx, .value = *value };

    if( dfdd >= 0 ) {

        if( !ioctl( dfdd, write ? DFDD_MSR_WRITE : DFDD_MSR_READ, &d ) ) {

            *value = d.value;
            return 0;
        }
        if( errno != EINVAL ) {

            return 1;
        }
        // An older driver, which has no MSRs
        // 較舊的驅動程式，不支援 MSR
    }

    return direct_msr( write, cpu, idx, value );
}


/*
 * Reads one MSR. Nonzero if the CPU or the system refuses it.
 * 讀取一個 MSR。CPU 或系統拒絕時傳回非零。
 */
int hal_msr_read( int cpu, uint32_t idx, uint64_t *value ) {

    *value = 0;
    return msr( 0, cpu, idx, value );
}


/*
 * Writes one MSR. Nonzero if the CPU or the system refuses it.
 * 寫入一個 MSR。CPU 或系統拒絕時傳回非零。
 */
int hal_msr_write( int cpu, uint32_t idx, uint64_t value ) {

    return msr( 1, cpu, idx, &value );
}


/*
 * Only on UEFI systems, one NAME=address in each line
 * 只有 UEFI 系統才有，每行為 NAME=位址
 */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    char line[ 80 ];
    FILE *f = fopen( "/sys/firmware/efi/systab", "r" );

    if( !f ) {

        return;
    }

    while( fgets( line, sizeof( line ), f ) ) {

        if( !strncmp( line, "ACPI20=", 7 ) || (!*rsdp && !strncmp( line, "ACPI=", 5 )) ) {

            *rsdp = strtoull( strchr( line, '=' ) + 1, NULL, 0 );
        }
        if( !strncmp( line, "SMBIOS3=", 8 ) || (!*smbios && !strncmp( line, "SMBIOS=", 7 )) ) {

            *smbios = strtoull( strchr( line, '=' ) + 1, NULL, 0 );
        }
    }

    fclose( f );
}


/*
 * UEFI variables, one file each: name-guid. It starts with the attributes.
 * UEFI 變數，每個變數一個檔案，檔名為 name-guid，內容以屬性開頭。
 */
#define EFIVARS     "/sys/firmware/efi/efivars"

static const uint8_t guid_order[ 16 ] = { 3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15 };


/*
 * The next UEFI variable, from the first one again if first is set. Nonzero
 * after the last.
 *
 * 取得下一個 UEFI 變數；first 不為 0 時從頭開始。超過最後一個時傳回非零。
 */
int hal_var_next( HalVar *v, int first ) {

    static DIR *dir;
    struct dirent *entry;
    const char *text;
    unsigned int byte;
    int i, len;

    if( first ) {

        if( dir ) {

            closedir( dir );
        }
        dir = opendir( EFIVARS );
    }

    while( dir && (entry = readdir( dir )) ) {

        // 36 characters of GUID and a hyphen
        // 36 個字元的 GUID 加上一個連字號
        len = strlen( entry->d_name ) - 37;
        if( (len <= 0) || (len >= HAL_VAR_NAME) || (entry->d_name[ len ] != '-') ) {

            continue;
        }

        for( i = 0 ; i < len ; i++ ) {

            v->name[ i ] = (unsigned char)entry->d_name[ i ];
        }
        v->name[ i ] = 0;

        text = entry->d_name + len + 1;
        for( i = 0 ; i < 16 ; i++ ) {

            text += (*text == '-');
            if( sscanf( text, "%2x", &byte ) != 1 ) {

                break;
            }
            v->guid[ guid_order[ i ] ] = byte;
            text += 2;
        }
        if( i == 16 ) {

            return 0;
        }
    }

    if( dir ) {

        closedir( dir );
        dir = NULL;
    }
    return 1;
}


/*
 * The contents of a UEFI variable. Returns the length, negative if it failed.
 * 讀取 UEFI 變數的內容。傳回長度，失敗時為負值。
 */
long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max ) {

    char path[ sizeof( EFIVARS ) + HAL_VAR_NAME + 40 ];
    struct iovec parts[ 2 ] = { { attr, 4 }, { buf, max } };
    char *p = path + sprintf( path, "%s/", EFIVARS );
    ssize_t len;
    int i, fd;

    *attr = 0;
    for( i = 0 ; v->name[ i ] ; i++ ) {

        *p++ = v->name[ i ];
    }
    for( i = 0 ; i < 16 ; i++ ) {

        p += sprintf( p, ((i == 0) || (i == 4) || (i == 6) || (i == 8) || (i == 10)) ? "-%02x" : "%02x"
                    , v->guid[ guid_order[ i ] ] );
    }

    fd = open( path, O_RDONLY );
    if( fd < 0 ) {

        return -1;
    }

    // One call, as the file does not support reading at an offset everywhere
    // 必須一次讀完，因為此類檔案不一定支援從偏移處讀取
    len = readv( fd, parts, 2 );
    close( fd );
    return (len >= 4) ? len - 4 : -1;
}
