/*
 * LFDD - Linux Firmware Debug Driver
 * File: lfdd.h
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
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
#define LFDD_VERSION            "2.1.0"


#define LFDD_DEFAULT_PATH       "/dev/lfdd"
#define LFDD_MASSBUF_SIZE       256
#define LFDD_PCI_ADDR_PORT      0xcf8
#define LFDD_PCI_DATA_PORT      0xcfc


/*
 * IOCTL commands
 */
enum {

	LFDD_PCI_READ_BYTE = 0,
	LFDD_PCI_READ_WORD,
	LFDD_PCI_READ_DWORD,
	LFDD_PCI_WRITE_BYTE,
	LFDD_PCI_WRITE_WORD,
	LFDD_PCI_WRITE_DWORD,
	LFDD_PCI_READ_256BYTE,

	LFDD_PCIE_READ_BYTE,
	LFDD_PCIE_READ_WORD,
	LFDD_PCIE_READ_DWORD,
	LFDD_PCIE_WRITE_BYTE,
	LFDD_PCIE_WRITE_WORD,
	LFDD_PCIE_WRITE_DWORD,
	LFDD_PCIE_READ_256BYTE,
		
	LFDD_MEM_READ_BYTE,
	LFDD_MEM_READ_WORD,
	LFDD_MEM_READ_DWORD,
	LFDD_MEM_WRITE_BYTE,
	LFDD_MEM_WRITE_WORD,
	LFDD_MEM_WRITE_DWORD,
	LFDD_MEM_READ_256BYTE,

	LFDD_IO_READ_BYTE,
	LFDD_IO_READ_WORD,
	LFDD_IO_READ_DWORD,
	LFDD_IO_WRITE_BYTE,
	LFDD_IO_WRITE_WORD,
	LFDD_IO_WRITE_DWORD,
	LFDD_IO_READ_256BYTE,

	LFDD_I2C_READ_BYTE,
	LFDD_I2C_WRITE_BYTE,

	LFDD_NVRAM_READ_BYTE,
	LFDD_NVRAM_WRITE_BYTE,

	LFDD_MSR_READ,
	LFDD_MSR_WRITE
};


struct lfdd_pci_t {

    unsigned char   bus;
    unsigned char   dev;
    unsigned char   fun;
    unsigned char   reg;

    unsigned int    buf;
    unsigned char   mass_buf[ LFDD_MASSBUF_SIZE ];
};


/* PCIe: reg covers the whole 4KB extended configuration space */
struct lfdd_pcie_t {

    unsigned char   bus;
    unsigned char   dev;
    unsigned char   fun;
    unsigned char   pad;
    unsigned short  reg;
    unsigned short  pad2;

    unsigned int    buf;
    unsigned char   mass_buf[ LFDD_MASSBUF_SIZE ];
};


/* 64-bit address; explicit padding keeps the layout equal on 32/64-bit */
struct lfdd_mem_t {

    unsigned long long  addr;

    unsigned int    buf;
    unsigned int    pad;
    unsigned char   mass_buf[ LFDD_MASSBUF_SIZE ];
};


/* For memory and I/O, *_READ_256BYTE takes the access size in buf: 2, 4, else 1 */
struct lfdd_io_t {

    unsigned int    addr;

    unsigned int    buf;
    unsigned char   mass_buf[ LFDD_MASSBUF_SIZE ];
};


struct lfdd_i2c_t {

	unsigned char	addr;
	unsigned char	off;

	unsigned char	buf;
	unsigned char	mass_buf[ LFDD_MASSBUF_SIZE ];
};


/* EIO if the CPU does not have it, ENXIO if there is no such CPU */
struct lfdd_msr_t {

    unsigned int        cpu;
    unsigned int        idx;
    unsigned long long  value;
};


#ifdef LFDD_DEBUG
#define DBGPRINT( msg, args... )	printk( KERN_INFO "lfdd %s: " msg, __func__, ##args );
#else
#define DBGPRINT( msg, args... )	do{ }while( 0 ); 
#endif


#ifdef __KERNEL__
/* size is 1, 2 or 4 */
unsigned int lfdd_io_read( unsigned int addr, int size );
void lfdd_io_write( unsigned int value, unsigned int addr, int size );
void lfdd_io_read_256byte( struct lfdd_io_t *pio, int size );

unsigned int lfdd_mem_read( unsigned long long addr, int size );
int lfdd_mem_write( unsigned int value, unsigned long long addr, int size );
void lfdd_mem_read_256byte( struct lfdd_mem_t *pmem, int size );

unsigned int lfdd_pci_read( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, int size );
int lfdd_pci_write( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, unsigned int value, int size );
void lfdd_pci_read_mass( unsigned char bus, unsigned char dev, unsigned char fun, unsigned int reg, unsigned char *buf );
#endif
