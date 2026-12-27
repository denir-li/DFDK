/*
 * DFDK - Denir Firmware Debug Kit
 * File: linux/direct.c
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
 * Linux without the dfdd driver:
 *   /sys/bus/pci/devices/.../config    PCI and PCIe configuration space
 *   /dev/mem                           MMIO, ROM, firmware tables
 *   /proc/kcore                        system RAM, read only
 *   /dev/cpu/.../msr                   MSRs, if the module msr is loaded
 *
 * CONFIG_STRICT_DEVMEM, which distributions enable, keeps /dev/mem away from
 * system RAM. The kernel lockdown mode (Secure Boot) disables /dev/mem and
 * writing to the PCI configuration space.
 *
 * 不使用 dfdd 驅動程式的 Linux：
 *   /sys/bus/pci/devices/.../config    PCI 與 PCIe 組態空間
 *   /dev/mem                           MMIO、ROM、韌體表格
 *   /proc/kcore                        系統 RAM，唯讀
 *   /dev/cpu/.../msr                   MSR，需載入 msr 模組
 *
 * 發行版會啟用 CONFIG_STRICT_DEVMEM，使 /dev/mem 無法存取系統 RAM。核心的
 * lockdown 模式（Secure Boot）則會停用 /dev/mem，並禁止寫入 PCI 組態空間。
 */
#define _FILE_OFFSET_BITS 64

#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "../hal.h"
#include "../posix/posix.h"
#include "../x86/x86.h"
#include "direct.h"


/*
 * Where the kernel text mapping starts. Only the direct mapping is of use.
 * 核心程式碼對應區的起點。只有直接對應區才有用處。
 */
#define KERNEL_TEXT_MAP     0xffffffff80000000ull


/*
 * System RAM in /proc/kcore
 * /proc/kcore 中的系統 RAM
 */
typedef struct {

    uint64_t    addr;
    uint64_t    size;
    off_t       offset;

} RamRange;

static RamRange *ram;
static int ram_count;
static int mem_fd = -1, kcore_fd = -1;
static size_t page_size;


/*
 * The program headers give the physical address of each range, except on
 * old kernels, where it is always 0.
 *
 * program header 會提供各段範圍的實體位址，但在舊核心上永遠為 0。
 */
static void find_ram( void ) {

    Elf64_Ehdr eh;
    Elf64_Phdr ph;
    int i;

    // /proc/kcore is an ELF core file, with one program header for each range
    // /proc/kcore 是 ELF core 格式的檔案，每段範圍各有一個 program header
    if( (pread( kcore_fd, &eh, sizeof( eh ), 0 ) != sizeof( eh ))
        || memcmp( eh.e_ident, ELFMAG, SELFMAG )
        || (eh.e_ident[ EI_CLASS ] != ELFCLASS64)
        || !(ram = calloc( eh.e_phnum, sizeof( *ram ) )) ) {

        return;
    }

    for( i = 0 ; i < eh.e_phnum ; i++ ) {

        if( pread( kcore_fd, &ph, sizeof( ph ), eh.e_phoff + i * sizeof( ph ) ) != sizeof( ph ) ) {

            return;
        }

        if( (ph.p_type == PT_LOAD) && ph.p_paddr && (ph.p_paddr != ~(Elf64_Addr)0)
            && (ph.p_vaddr < KERNEL_TEXT_MAP) ) {

            ram[ ram_count ].addr = ph.p_paddr;
            ram[ ram_count ].size = ph.p_filesz;
            ram[ ram_count ].offset = ph.p_offset;
            ram_count++;
        }
    }
}


/*
 * Opens what the kernel offers. Nothing here is required.
 * 開啟核心提供的介面。這裡沒有任何一項是必要的。
 */
void direct_open( void ) {

    page_size = getpagesize();

    // Either may be denied, which the affected screens then tell.
    // O_SYNC: uncached, as MMIO has to be.
    // 兩者都可能被拒絕，受影響的畫面會自行說明。
    // O_SYNC：不經快取，MMIO 必須如此。
    mem_fd = open( "/dev/mem", O_RDWR | O_SYNC );
    kcore_fd = open( "/proc/kcore", O_RDONLY );
    if( kcore_fd >= 0 ) {

        find_ram();
    }
}


/*
 * Closes them again.
 * 關閉上述介面。
 */
void direct_close( void ) {

    if( mem_fd >= 0 )       close( mem_fd );
    if( kcore_fd >= 0 )     close( kcore_fd );
    free( ram );
}


/*
 * PCI. Devices the kernel does not know read as all ones.
 * PCI。核心不認得的裝置，讀取結果為全 1。
 */
static int open_config( int bus, int dev, int fun, int flags ) {

    char path[ 64 ];

    snprintf( path, sizeof( path ), "/sys/bus/pci/devices/0000:%02x:%02x.%x/config", bus, dev, fun );
    return open( path, flags );
}


/*
 * Reads from the config file of a device in sysfs.
 * 從 sysfs 中裝置的 config 檔讀取。
 */
static void read_config( int bus, int dev, int fun, int reg, uint8_t *buf, int len ) {

    int fd = open_config( bus, dev, fun, O_RDONLY );

    memset( buf, 0xff, len );
    if( fd >= 0 ) {

        // Short for devices without the extended space
        // 沒有延伸空間的裝置，讀到的長度會較短
        if( pread( fd, buf, len, reg ) < 0 ) {

            memset( buf, 0xff, len );
        }
        close( fd );
    }
}


/*
 * As hal_pci_read16().
 * 同 hal_pci_read16()。
 */
int direct_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint8_t buf[ 2 ];

    read_config( bus, dev, fun, reg, buf, 2 );
    *value = buf[ 0 ] | (buf[ 1 ] << 8);
    return 0;
}


/*
 * As hal_pci_write().
 * 同 hal_pci_write()。
 */
int direct_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    int fd = open_config( bus, dev, fun, O_RDWR );

    // Little endian, and the kernel writes aligned values in one go
    // little endian，且核心會以單次存取寫入對齊的值
    if( (fd < 0) || (pwrite( fd, &value, size, reg ) != size) ) {

        posix_notice( (errno == EPERM) ? "Not written: "POSIX_DENIED : "Not written: no such register" );
    }

    if( fd >= 0 ) {

        close( fd );
    }
    return 0;
}


/*
 * As hal_pci_read_page().
 * 同 hal_pci_read_page()。
 */
int direct_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    read_config( bus, dev, fun, page * HAL_PAGE_SIZE, buf, HAL_PAGE_SIZE );
    return 0;
}


/*
 * Physical memory. Mapped for each access: the kernel takes a mapping back
 * when a driver claims the range, and using it then would be a SIGBUS.
 *
 * 實體記憶體。每次存取都重新對應：驅動程式取得該範圍時，核心會收回既有的對應，
 * 繼續使用將造成 SIGBUS。
 */
static volatile uint8_t *map( uint64_t addr, int prot, void **base ) {

    if( mem_fd < 0 ) {

        errno = EPERM;
        return NULL;
    }

    if( (off_t)addr < 0 ) {

        errno = EINVAL;
        return NULL;
    }

    *base = mmap( NULL, page_size, prot, MAP_SHARED, mem_fd, (off_t)(addr & ~(uint64_t)(page_size - 1)) );
    if( *base == MAP_FAILED ) {

        return NULL;
    }

    return (volatile uint8_t *)*base + (addr & (page_size - 1));
}


/*
 * The range of /proc/kcore with this address, NULL if it is not RAM.
 * /proc/kcore 中包含此位址的範圍；不是 RAM 時為 NULL。
 */
static const RamRange *find_range( uint64_t addr ) {

    int i;

    for( i = 0 ; i < ram_count ; i++ ) {

        if( (addr >= ram[ i ].addr) && ((addr - ram[ i ].addr) < ram[ i ].size) ) {

            return &ram[ i ];
        }
    }

    return NULL;
}


/*
 * As hal_mem_write().
 * 同 hal_mem_write()。
 */
int direct_mem_write( uint64_t addr, uint32_t value, int size ) {

    void *base;
    volatile uint8_t *p = map( addr, PROT_READ | PROT_WRITE, &base );

    if( p ) {

        x86_poke( p, value, size );
        munmap( base, page_size );
    }
    else if( (mem_fd >= 0) && find_range( addr ) ) {

        posix_notice( "Not written: system RAM needs the dfdd driver" );
    }
    else {

        posix_notice( (errno == EPERM) ? "Not written: "POSIX_DENIED : "Not written: address cannot be mapped" );
    }

    return 0;
}


/*
 * A piece within one page
 * 位於單一分頁內的一段
 */
static void read_piece( uint64_t addr, uint8_t *buf, int len, int size ) {

    const RamRange *r = find_range( addr );
    volatile uint8_t *p;
    void *base;
    int i;

    if( r && (pread( kcore_fd, buf, len, r->offset + (off_t)(addr - r->addr) ) == len) ) {

        return;
    }

    memset( buf, 0xff, len );

    p = map( addr, PROT_READ, &base );
    if( !p ) {

        posix_notice( (errno == EPERM) ? "Not readable: "POSIX_DENIED : "Not readable: address cannot be mapped" );
        return;
    }

    for( i = 0 ; i < len ; i += size ) {

        hal_put( buf + i, x86_peek( p + i, size ), size );
    }
    munmap( base, page_size );
}


/*
 * As hal_mem_read_page(). RAM comes from /proc/kcore, the rest from /dev/mem.
 * 同 hal_mem_read_page()。RAM 由 /proc/kcore 讀取，其餘由 /dev/mem 讀取。
 */
int direct_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    int done, len;

    // At most two pieces, split at the page boundary
    // 最多分成兩段，在分頁邊界切開
    for( done = 0 ; done < HAL_PAGE_SIZE ; done += len ) {

        len = page_size - ((addr + done) & (page_size - 1));
        if( len > (HAL_PAGE_SIZE - done) ) {

            len = HAL_PAGE_SIZE - done;
        }

        read_piece( addr + done, buf + done, len, size );
    }

    return 0;
}


/* MSRs */

/*
 * Reads or writes an MSR with the msr module of the kernel. Nonzero if that
 * is not possible.
 *
 * 透過核心的 msr 模組讀寫 MSR。做不到時傳回非零。
 */
int direct_msr( int write, int cpu, uint32_t idx, uint64_t *value ) {

    char path[ 32 ];
    ssize_t len;
    int fd;

    snprintf( path, sizeof( path ), "/dev/cpu/%d/msr", cpu );
    fd = open( path, write ? O_WRONLY : O_RDONLY );
    if( fd < 0 ) {

        posix_notice( (errno == ENOENT) ? "MSRs need the kernel module msr (modprobe msr) or dfdd"
                                        : "Not accessible: "POSIX_DENIED );
        return 1;
    }

    len = write ? pwrite( fd, value, 8, idx ) : pread( fd, value, 8, idx );
    if( (len != 8) && (errno == EPERM) ) {

        posix_notice( "Not written: "POSIX_DENIED );
    }
    close( fd );
    return len != 8;
}
