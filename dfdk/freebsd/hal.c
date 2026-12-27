/*
 * DFDK - Denir Firmware Debug Kit
 * File: freebsd/hal.c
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
 * FreeBSD: no driver of our own is needed.
 *   /dev/pci   PCI and PCIe configuration space
 *   /dev/io    opening it gives this process I/O privilege
 *   /dev/mem   physical memory, mapped one page at a time
 *   /dev/cpuctl*   MSRs, if the module cpuctl is loaded
 * All three need root and kern.securelevel <= 0.
 *
 * FreeBSD：不需要自己的驅動程式。
 *   /dev/pci   PCI 與 PCIe 組態空間
 *   /dev/io    開啟後，此程序即取得 I/O 權限
 *   /dev/mem   實體記憶體，一次對應一個分頁
 *   /dev/cpuctl*   MSR，需載入 cpuctl 模組
 * 都需要 root，且 kern.securelevel <= 0。
 */
#include <sys/types.h>
#include <sys/cpuctl.h>
#include <sys/efi.h>
#include <sys/efiio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/pciio.h>
#include <errno.h>
#include <fcntl.h>
#include <kenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../hal.h"
#include "../posix/posix.h"
#include "../x86/x86.h"


const char *platform_device = NULL;
const char *const platform_pciids[] = {

    "/usr/local/share/pciids/pci.ids",      /* pciids package / 來自 pciids 套件 */
    "/usr/share/misc/pci_vendors",          /* base system / 來自基本系統 */
    NULL
};

static int pci_fd = -1, io_fd = -1, mem_fd = -1;
static volatile uint8_t *page;              /* the mapped page / 目前已對應的分頁 */
static uint64_t page_addr;
static size_t page_size;


/*
 * Opens a device file, or says on stderr why it is not possible.
 * 開啟裝置檔；無法開啟時在 stderr 說明原因。
 */
static int open_device( const char *path ) {

    int fd = open( path, O_RDWR );

    if( fd < 0 ) {

        fprintf( stderr, "Cannot open %s: %s\n", path, strerror( errno ) );
    }

    return fd;
}


/*
 * Gets access to the hardware. Nonzero, after saying why, if that fails.
 * 取得硬體存取權。失敗時先說明原因，再傳回非零。
 */
int platform_open( const char *device ) {

    (void)device;
    page_size = getpagesize();

    if( ((pci_fd = open_device( "/dev/pci" )) < 0)
        || ((io_fd = open_device( "/dev/io" )) < 0)
        || ((mem_fd = open_device( "/dev/mem" )) < 0) ) {

        platform_close();
        return 1;
    }

    return 0;
}


/*
 * Gives the access back.
 * 釋放硬體存取權。
 */
void platform_close( void ) {

    if( page ) {

        munmap( (void *)page, page_size );
        page = NULL;
    }
    if( pci_fd >= 0 )   close( pci_fd );
    if( io_fd >= 0 )    close( io_fd );
    if( mem_fd >= 0 )   close( mem_fd );
}


/*
 * Which of the optional abilities this platform has.
 * 此平台具備哪些選用能力。
 */
unsigned int hal_caps( void ) {

    return HAL_CAP_PCIEXT | HAL_CAP_MEM64 | HAL_CAP_MSR | HAL_CAP_VARS;
}


/*
 * PCI. ENODEV means there is no such device, which reads as all ones.
 * PCI。ENODEV 表示沒有此裝置，此時讀取結果為全 1。
 */
static int pci_access( unsigned long cmd, int bus, int dev, int fun, int reg, int width, uint32_t *value ) {

    struct pci_io io;

    memset( &io, 0, sizeof( io ) );
    io.pi_sel.pc_bus = bus;
    io.pi_sel.pc_dev = dev;
    io.pi_sel.pc_func = fun;
    io.pi_reg = reg;
    io.pi_width = width;
    io.pi_data = *value;

    if( ioctl( pci_fd, cmd, &io ) ) {

        *value = 0xffffffff;
        return (errno == ENODEV) ? 0 : posix_fail();
    }

    *value = io.pi_data;
    return 0;
}


/*
 * Reads 16 bits of the configuration space.
 * 讀取組態空間的 16 位元。
 */
int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint32_t data = 0;
    int failed = pci_access( PCIOCREAD, bus, dev, fun, reg, 2, &data );

    *value = data;
    return failed;
}


/*
 * Writes one value to the configuration space, and no other bytes.
 * 將一個值寫入組態空間，不影響其他位元組。
 */
int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    uint32_t data = value;

    return pci_access( PCIOCWRITE, bus, dev, fun, reg, size, &data );
}


/*
 * Reads one of the 16 pages of 256 bytes.
 * 讀取 16 頁中的一頁，每頁 256 位元組。
 */
int hal_pci_read_page( int bus, int dev, int fun, int num, uint8_t *buf ) {

    uint32_t data;
    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += 4 ) {

        data = 0;
        if( pci_access( PCIOCREAD, bus, dev, fun, num * HAL_PAGE_SIZE + i, 4, &data ) ) {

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
 * Maps the page of an address, if it is not the one that is mapped already.
 * NULL if that fails.
 *
 * 對應某位址所在的分頁（若尚未對應）。失敗時為 NULL。
 */
static volatile uint8_t *map( uint64_t addr ) {

    uint64_t base = addr & ~(uint64_t)(page_size - 1);
    void *p;

    if( !page || (base != page_addr) ) {

        if( page ) {

            munmap( (void *)page, page_size );
            page = NULL;
        }

        // Fails above the highest physical address of the CPU
        // 超出 CPU 最高實體位址時會失敗
        p = mmap( NULL, page_size, PROT_READ | PROT_WRITE, MAP_SHARED, mem_fd, (off_t)base );
        if( p == MAP_FAILED ) {

            return NULL;
        }

        page = p;
        page_addr = base;
    }

    return page + (addr - base);
}


/*
 * Writes one value to physical memory with one access.
 * 以單次存取將一個值寫入實體記憶體。
 */
int hal_mem_write( uint64_t addr, uint32_t value, int size ) {

    volatile uint8_t *p = map( addr );

    if( p ) {

        x86_poke( p, value, size );
    }

    return 0;
}


/*
 * Reads 256 bytes of physical memory, size bytes at a time.
 * 讀取 256 位元組的實體記憶體，每次存取 size 位元組。
 */
int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    volatile uint8_t *p;
    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += size ) {

        p = map( addr + i );
        hal_put( buf + i, p ? x86_peek( p, size ) : 0xffffffff, size );
    }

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
 * One request to the device of a CPU, which is opened for it.
 * 開啟指定 CPU 的裝置，並送出一次請求。
 */
static int msr( unsigned long cmd, int cpu, uint32_t idx, uint64_t *value ) {

    cpuctl_msr_args_t args = { .msr = idx, .data = *value };
    char path[ 32 ];
    int fd, failed;

    snprintf( path, sizeof( path ), "/dev/cpuctl%d", cpu );
    fd = open( path, (cmd == CPUCTL_WRMSR) ? O_RDWR : O_RDONLY );
    if( fd < 0 ) {

        posix_notice( (errno == ENOENT) ? "MSRs need the module cpuctl: kldload cpuctl" : "Not accessible: "POSIX_DENIED );
        return 1;
    }

    failed = ioctl( fd, cmd, &args );
    close( fd );
    *value = args.data;
    return failed;
}


/*
 * Reads one MSR. Nonzero if the CPU or the system refuses it.
 * 讀取一個 MSR。CPU 或系統拒絕時傳回非零。
 */
int hal_msr_read( int cpu, uint32_t idx, uint64_t *value ) {

    *value = 0;
    return msr( CPUCTL_RDMSR, cpu, idx, value );
}


/*
 * Writes one MSR. Nonzero if the CPU or the system refuses it.
 * 寫入一個 MSR。CPU 或系統拒絕時傳回非零。
 */
int hal_msr_write( int cpu, uint32_t idx, uint64_t value ) {

    return msr( CPUCTL_WRMSR, cpu, idx, &value );
}


/*
 * The boot loader leaves them in the kernel environment
 * 開機載入程式會將它們留在核心環境變數中
 */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    char text[ 64 ];

    if( kenv( KENV_GET, "acpi.rsdp", text, sizeof( text ) ) > 0 ) {

        *rsdp = strtoull( text, NULL, 0 );
    }
    if( kenv( KENV_GET, "hint.smbios.0.mem", text, sizeof( text ) ) > 0 ) {

        *smbios = strtoull( text, NULL, 0 );
    }
}


/*
 * UEFI variables, through /dev/efi, which only exists after a UEFI boot
 * UEFI 變數，透過 /dev/efi 存取，只有以 UEFI 開機時才存在
 */
static int var_ioctl( unsigned long cmd, struct efi_var_ioc *var ) {

    int fd = open( "/dev/efi", O_RDWR );
    int failed;

    if( fd < 0 ) {

        return 1;
    }

    failed = ioctl( fd, cmd, var );
    close( fd );
    return failed;
}


/*
 * The next UEFI variable, from the first one again if first is set. Nonzero
 * after the last.
 *
 * 取得下一個 UEFI 變數；first 不為 0 時從頭開始。超過最後一個時傳回非零。
 */
int hal_var_next( HalVar *v, int first ) {

    struct efi_var_ioc var;

    if( first ) {

        memset( v, 0, sizeof( *v ) );
    }

    memset( &var, 0, sizeof( var ) );
    var.name = v->name;
    var.namesize = sizeof( v->name );
    memcpy( &var.vendor, v->guid, 16 );

    // A name that does not fit ends the list, there is no way around it
    // 名稱過長會使清單提前結束，無法避免
    if( var_ioctl( EFIIOC_VAR_NEXT, &var ) || (var.namesize > sizeof( v->name )) || !v->name[ 0 ] ) {

        return 1;
    }

    memcpy( v->guid, &var.vendor, 16 );
    return 0;
}


/*
 * The contents of a UEFI variable. Returns the length, negative if it failed.
 * 讀取 UEFI 變數的內容。傳回長度，失敗時為負值。
 */
long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max ) {

    struct efi_var_ioc var;
    int len = 0;

    *attr = 0;
    while( v->name[ len++ ] ) {

    }

    memset( &var, 0, sizeof( var ) );
    var.name = (efi_char *)(uintptr_t)v->name;
    var.namesize = len * 2;
    memcpy( &var.vendor, v->guid, 16 );
    var.data = buf;
    var.datasize = max;

    // Without room for it, only the size is returned
    // 沒有提供足夠空間時，只會傳回大小
    if( var_ioctl( EFIIOC_VAR_GET, &var ) || !var.data || (var.datasize > max) ) {

        return -1;
    }

    *attr = var.attrib;
    return var.datasize;
}
