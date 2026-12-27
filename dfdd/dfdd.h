/*
 * DFDD - Denir Firmware Debug Driver
 * File: dfdd.h
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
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
 * The interface between the kernel module and dfdk: command numbers and the
 * structures that go with them. Both sides have to be built from the same
 * version.
 *
 * 核心模組與 dfdk 之間的介面：命令編號及其對應的結構。兩邊必須由相同版本編譯
 * 而來。
 */
#define DFDD_VERSION            "0.9.0"


#define DFDD_DEFAULT_PATH       "/dev/dfdd"
#define DFDD_MASSBUF_SIZE       256
#define DFDD_PCI_ADDR_PORT      0xcf8
#define DFDD_PCI_DATA_PORT      0xcfc


/*
 * IOCTL commands
 * IOCTL 命令。每一組都依 byte、word、dword 排列，dfdd_size() 依賴這個順序。
 */
enum {

	DFDD_PCI_READ_BYTE = 0,
	DFDD_PCI_READ_WORD,
	DFDD_PCI_READ_DWORD,
	DFDD_PCI_WRITE_BYTE,
	DFDD_PCI_WRITE_WORD,
	DFDD_PCI_WRITE_DWORD,
	DFDD_PCI_READ_256BYTE,

	DFDD_PCIE_READ_BYTE,
	DFDD_PCIE_READ_WORD,
	DFDD_PCIE_READ_DWORD,
	DFDD_PCIE_WRITE_BYTE,
	DFDD_PCIE_WRITE_WORD,
	DFDD_PCIE_WRITE_DWORD,
	DFDD_PCIE_READ_256BYTE,
		
	DFDD_MEM_READ_BYTE,
	DFDD_MEM_READ_WORD,
	DFDD_MEM_READ_DWORD,
	DFDD_MEM_WRITE_BYTE,
	DFDD_MEM_WRITE_WORD,
	DFDD_MEM_WRITE_DWORD,
	DFDD_MEM_READ_256BYTE,

	DFDD_IO_READ_BYTE,
	DFDD_IO_READ_WORD,
	DFDD_IO_READ_DWORD,
	DFDD_IO_WRITE_BYTE,
	DFDD_IO_WRITE_WORD,
	DFDD_IO_WRITE_DWORD,
	DFDD_IO_READ_256BYTE,

	DFDD_I2C_READ_BYTE,
	DFDD_I2C_WRITE_BYTE,

	DFDD_NVRAM_READ_BYTE,
	DFDD_NVRAM_WRITE_BYTE,

	DFDD_MSR_READ,
	DFDD_MSR_WRITE
};


struct dfdd_pci_t {

    unsigned char   bus;
    unsigned char   dev;
    unsigned char   fun;
    unsigned char   reg;

    unsigned int    buf;
    unsigned char   mass_buf[ DFDD_MASSBUF_SIZE ];
};


/*
 * PCIe: reg covers the whole 4KB extended configuration space
 * PCIe：reg 涵蓋整個 4KB 延伸組態空間
 */
struct dfdd_pcie_t {

    unsigned char   bus;
    unsigned char   dev;
    unsigned char   fun;
    unsigned char   pad;
    unsigned short  reg;
    unsigned short  pad2;

    unsigned int    buf;
    unsigned char   mass_buf[ DFDD_MASSBUF_SIZE ];
};


/*
 * 64-bit address; explicit padding keeps the layout equal on 32/64-bit
 * 64 位元位址；明確的填充欄位讓 32 與 64 位元程式的結構配置相同
 */
struct dfdd_mem_t {

    unsigned long long  addr;

    unsigned int    buf;
    unsigned int    pad;
    unsigned char   mass_buf[ DFDD_MASSBUF_SIZE ];
};


/*
 * For memory and I/O, *_READ_256BYTE takes the access size in buf: 2, 4, else 1
 * 對記憶體與 I/O 而言，*_READ_256BYTE 的存取寬度由 buf 傳入：2、4，其餘視為 1
 */
struct dfdd_io_t {

    unsigned int    addr;

    unsigned int    buf;
    unsigned char   mass_buf[ DFDD_MASSBUF_SIZE ];
};


struct dfdd_i2c_t {

	unsigned char	addr;
	unsigned char	off;

	unsigned char	buf;
	unsigned char	mass_buf[ DFDD_MASSBUF_SIZE ];
};


/*
 * EIO if the CPU does not have it, ENXIO if there is no such CPU
 * CPU 沒有該 MSR 時傳回 EIO，沒有該 CPU 時傳回 ENXIO
 */
struct dfdd_msr_t {

    unsigned int        cpu;
    unsigned int        idx;
    unsigned long long  value;
};


#ifdef DFDD_DEBUG
#define DBGPRINT( msg, args... )	printk( KERN_INFO "dfdd %s: " msg, __func__, ##args );
#else
#define DBGPRINT( msg, args... )	do{ }while( 0 ); 
#endif


#ifdef __KERNEL__
/*
 * size is 1, 2 or 4
 * size 為 1、2 或 4
 */
unsigned int dfdd_io_read( unsigned int addr, int size );
void dfdd_io_write( unsigned int value, unsigned int addr, int size );
void dfdd_io_read_256byte( struct dfdd_io_t *pio, int size );

unsigned int dfdd_mem_read( unsigned long long addr, int size );
int dfdd_mem_write( unsigned int value, unsigned long long addr, int size );
void dfdd_mem_read_256byte( struct dfdd_mem_t *pmem, int size );

unsigned int dfdd_pci_read( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, int size );
int dfdd_pci_write( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, unsigned int value, int size );
void dfdd_pci_read_mass( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, unsigned char *buf );
#endif
