/*
 * DFDK - Denir Firmware Debug Kit
 * File: haiku/hal.c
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
 * Haiku: the "poke" driver that comes with the system.
 *
 * Opening it gives this process I/O privilege. Its PCI calls take an 8-bit
 * offset, so the PCIe extended space is reached through ECAM instead, which
 * needs the ACPI tables to be findable in the BIOS area (not on UEFI boot).
 *
 * Haiku：使用系統內建的 "poke" 驅動程式。
 *
 * 開啟後，此程序即取得 I/O 權限。它的 PCI 呼叫只接受 8 位元偏移，所以 PCIe 延
 * 伸空間改由 ECAM 存取，前提是能在 BIOS 區域找到 ACPI 表格（以 UEFI 開機時不
 * 行）。
 */
#include <Drivers.h>
#include <OS.h>
#include <PCI.h>
#include <cpuid.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "poke.h"      /* copy of a Haiku private header, MIT / Haiku 私有標頭檔的副本，MIT 授權 */

#include "../hal.h"
#include "../posix/posix.h"
#include "../x86/x86.h"


#define MAP_SIZE    B_PAGE_SIZE


const char *platform_device = NULL;
const char *const platform_pciids[] = {

    "pci.ids",
    NULL
};

static int poke_fd = -1;
static mem_map_args mapping;
static int mapped;
static uint64_t phys_limit;         /* first address the CPU cannot reach / CPU 無法存取的第一個位址 */


/*
 * Gives the mapped page back.
 * 釋放已對應的分頁。
 */
static void unmap( void ) {

    if( mapped ) {

        ioctl( poke_fd, POKE_UNMAP_MEMORY, &mapping, sizeof( mapping ) );
        mapped = 0;
    }
}


/*
 * Maps the page of an address, if it is not the one that is mapped already.
 * NULL if that fails.
 *
 * 對應某位址所在的分頁（若尚未對應）。失敗時為 NULL。
 */
static volatile uint8_t *map( uint64_t addr ) {

    uint64_t base = addr & ~(uint64_t)(MAP_SIZE - 1);

    // The driver maps such addresses anyway and the access then faults
    // 驅動程式仍會對應這類位址，但存取時會發生錯誤
    if( addr >= phys_limit ) {

        return NULL;
    }

    if( !mapped || (base != (uint64_t)mapping.physical_address) ) {

        unmap();

        memset( &mapping, 0, sizeof( mapping ) );
        mapping.signature = POKE_SIGNATURE;
        mapping.name = "dfdk";
        mapping.physical_address = base;
        mapping.size = MAP_SIZE;
        mapping.flags = B_ANY_ADDRESS;
        mapping.protection = B_READ_AREA | B_WRITE_AREA;

        if( (ioctl( poke_fd, POKE_MAP_MEMORY, &mapping, sizeof( mapping ) ) < 0)
            || (mapping.area < 0) ) {

            return NULL;
        }
        mapped = 1;
    }

    return (volatile uint8_t *)mapping.address + (addr - base);
}


/*
 * Reads one value of physical memory, see x86.h.
 * 讀取實體記憶體的一個值，請見 x86.h。
 */
uint32_t phys_read( uint64_t addr, int size ) {

    volatile uint8_t *p = map( addr );

    return p ? x86_peek( p, size ) : 0xffffffff;
}


/*
 * Writes one value to physical memory, see x86.h.
 * 將一個值寫入實體記憶體，請見 x86.h。
 */
void phys_write( uint64_t addr, uint32_t value, int size ) {

    volatile uint8_t *p = map( addr );

    if( p ) {

        x86_poke( p, value, size );
    }
}


/*
 * Physical address width from CPUID, 36 bits if not reported
 * 由 CPUID 取得實體位址寬度，未提供時視為 36 位元
 */
static uint64_t cpu_phys_limit( void ) {

    unsigned int eax = 0, ebx, ecx, edx;
    unsigned int bits = 36;

    if( __get_cpuid( 0x80000008, &eax, &ebx, &ecx, &edx ) && (eax & 0xff) ) {

        bits = eax & 0xff;
    }

    return (uint64_t)1 << bits;
}


/*
 * Gets access to the hardware. Nonzero, after saying why, if that fails.
 * 取得硬體存取權。失敗時先說明原因，再傳回非零。
 */
int platform_open( const char *device ) {

    (void)device;

    poke_fd = open( POKE_DEVICE_FULLNAME, O_RDWR );
    if( poke_fd < 0 ) {

        fprintf( stderr, "Cannot open %s: %s\n", POKE_DEVICE_FULLNAME, strerror( errno ) );
        return 1;
    }

    phys_limit = cpu_phys_limit();
    x86_find_ecam( 0 );
    return 0;
}


/*
 * Gives the access back.
 * 釋放硬體存取權。
 */
void platform_close( void ) {

    unmap();
    close( poke_fd );
}


/*
 * Which of the optional abilities this platform has.
 * 此平台具備哪些選用能力。
 */
unsigned int hal_caps( void ) {

    return HAL_CAP_MEM64 | (x86_has_ecam() ? HAL_CAP_PCIEXT : 0);
}


/* PCI */

/*
 * One PCI request to the driver, only for the first 256 bytes.
 * 向驅動程式送出一次 PCI 請求，只適用於前 256 位元組。
 */
static int pci_access( uint32 op, int bus, int dev, int fun, int reg, int size, uint32 *value ) {

    pci_io_args args;

    memset( &args, 0, sizeof( args ) );
    args.signature = POKE_SIGNATURE;
    args.bus = bus;
    args.device = dev;
    args.function = fun;
    args.offset = reg;
    args.size = size;
    args.value = *value;

    if( ioctl( poke_fd, op, &args, sizeof( args ) ) < 0 ) {

        return posix_fail();
    }

    *value = args.value;
    return 0;
}


/*
 * Reads 16 bits of the configuration space.
 * 讀取組態空間的 16 位元。
 */
int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint32 data = 0;
    int failed = pci_access( POKE_PCI_READ_CONFIG, bus, dev, fun, reg, 2, &data );

    *value = data;
    return failed;
}


/*
 * Writes one value to the configuration space, and no other bytes.
 * 將一個值寫入組態空間，不影響其他位元組。
 */
int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    uint32 data = value;
    uint64_t addr;

    if( reg > 0xff ) {

        addr = x86_ecam_addr( bus, dev, fun, reg );
        if( addr ) {

            phys_write( addr, value, size );
        }
        return 0;
    }

    return pci_access( POKE_PCI_WRITE_CONFIG, bus, dev, fun, reg, size, &data );
}


/*
 * Reads one of the 16 pages of 256 bytes.
 * 讀取 16 頁中的一頁，每頁 256 位元組。
 */
int hal_pci_read_page( int bus, int dev, int fun, int num, uint8_t *buf ) {

    uint64_t addr;
    uint32 data;
    int i;

    if( num ) {

        addr = x86_ecam_addr( bus, dev, fun, num * HAL_PAGE_SIZE );
        if( addr ) {

            x86_read_page( addr, buf, 4 );
            return 0;
        }

        for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

            buf[ i ] = 0xff;
        }
        return 0;
    }

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += 4 ) {

        data = 0;
        if( pci_access( POKE_PCI_READ_CONFIG, bus, dev, fun, i, 4, &data ) ) {

            return 1;
        }

        hal_put( buf + i, data, 4 );
    }

    return 0;
}


/*
 * Physical memory
 * 實體記憶體
 */

/*
 * Writes one value to physical memory with one access.
 * 以單次存取將一個值寫入實體記憶體。
 */
int hal_mem_write( uint64_t addr, uint32_t value, int size ) {

    phys_write( addr, value, size );
    return 0;
}


/*
 * Reads 256 bytes of physical memory, size bytes at a time.
 * 讀取 256 位元組的實體記憶體，每次存取 size 位元組。
 */
int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    x86_read_page( addr, buf, size );
    return 0;
}


/*
 * Where the ACPI and SMBIOS tables begin, as far as the system tells.
 * 系統所提供的 ACPI 與 SMBIOS 表格起始位址。
 */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    (void)rsdp;
    (void)smbios;
}
