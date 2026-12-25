/*
 * DFDD - Denir Firmware Debug Driver
 * File: windows/dfdd.c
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
 * Windows driver for dfdk.exe. It gives access to all of the hardware, so it
 * only opens for processes that may load drivers anyway: SeLoadDriverPrivilege
 * has to be enabled, which administrators can do and nobody else.
 *
 * Built with MinGW-w64, which has no structured exception handling for C.
 * All addresses are checked before they are used.
 */
#include <ntddk.h>
#include <cpuid.h>
#include <stdint.h>

#include "../../dfdk/x86/x86.h"
#include "dfddw.h"


#define CMOS_ADDR_PORT      0x70
#define CMOS_DATA_PORT      0x71
#define CR4_PAE             0x20

/* Not in the headers of MinGW-w64, or not in every Windows */
#define COPY_PHYSICAL       0x01
typedef NTSTATUS (NTAPI *CopyMemory_t)( PVOID, PHYSICAL_ADDRESS, SIZE_T, ULONG, SIZE_T * );
typedef PVOID (NTAPI *MapIoSpaceEx_t)( PHYSICAL_ADDRESS, SIZE_T, ULONG );

NTHALAPI ULONG NTAPI HalGetBusDataByOffset( BUS_DATA_TYPE, ULONG, ULONG, PVOID, ULONG, ULONG );
NTHALAPI ULONG NTAPI HalSetBusDataByOffset( BUS_DATA_TYPE, ULONG, ULONG, PVOID, ULONG, ULONG );

static CopyMemory_t copy_memory;            /* Windows 8.1 */
static MapIoSpaceEx_t map_io_space_ex;      /* Windows 10  */
static unsigned long long phys_limit;       /* first address the CPU cannot reach */


DRIVER_INITIALIZE DriverEntry;


/*
 * Physical memory
 */
static unsigned long long get_phys_limit( void ) {

    unsigned int eax = 0, ebx, ecx, edx;
    unsigned int bits = 36;

#ifdef __i386__
    // Without PAE, Windows would drop the upper half of an address
    uint32_t cr4;

    __asm__ __volatile__( "movl %%cr4, %0" : "=r"( cr4 ) );
    if( !(cr4 & CR4_PAE) ) {

        return 0x100000000ull;
    }
#endif

    if( __get_cpuid( 0x80000008, &eax, &ebx, &ecx, &edx ) && (eax & 0xff) ) {

        bits = eax & 0xff;
    }

    return 1ull << bits;
}


static int is_ram( unsigned long long addr, unsigned int len ) {

    PPHYSICAL_MEMORY_RANGE ranges = MmGetPhysicalMemoryRanges(), r;
    int found = 0;

    if( !ranges ) {

        return 0;
    }

    for( r = ranges ; r->NumberOfBytes.QuadPart ; r++ ) {

        if( (addr >= (unsigned long long)r->BaseAddress.QuadPart)
            && ((addr + len) <= (unsigned long long)(r->BaseAddress.QuadPart + r->NumberOfBytes.QuadPart)) ) {

            found = 1;
        }
    }

    ExFreePool( ranges );
    return found;
}


/* A piece within one page. Returns 0 if Windows does not allow it. */
static unsigned int mem_piece( int write, unsigned long long addr, unsigned char *data, unsigned int len, unsigned int width ) {

    PHYSICAL_ADDRESS phys;
    volatile unsigned char *p;
    SIZE_T done = 0;
    unsigned int i;
    uint32_t value = 0;
    int ram;

    if( addr >= phys_limit ) {

        return 0;
    }

    phys.QuadPart = addr;
    ram = is_ram( addr, len );

    if( ram && !write && copy_memory ) {

        return (NT_SUCCESS( copy_memory( data, phys, len, COPY_PHYSICAL, &done ) ) && (done == len)) ? len : 0;
    }

    // RAM has to be mapped the way Windows uses it, everything else uncached
    if( map_io_space_ex ) {

        p = map_io_space_ex( phys, len, PAGE_READWRITE | (ram ? 0 : PAGE_NOCACHE) );
    }
    else {

        p = MmMapIoSpace( phys, len, ram ? MmCached : MmNonCached );
    }
    if( !p ) {

        return 0;
    }

    for( i = 0 ; i < len ; i += width ) {

        if( write ) {

            RtlCopyMemory( &value, data + i, width );
            x86_poke( p + i, value, width );
        }
        else {

            value = x86_peek( p + i, width );
            RtlCopyMemory( data + i, &value, width );
        }
    }

    MmUnmapIoSpace( (PVOID)p, len );
    return len;
}


static unsigned int mem_access( struct dfddw_req_t *req ) {

    unsigned int done, len, total = 0;

    if( (req->addr + req->size) < req->addr ) {

        return 0;
    }

    // At most two pieces, split at the page boundary
    for( done = 0 ; done < req->size ; done += len ) {

        len = PAGE_SIZE - (unsigned int)((req->addr + done) & (PAGE_SIZE - 1));
        if( len > (req->size - done) ) {

            len = req->size - done;
        }
        total += mem_piece( req->write, req->addr + done, req->data + done, len, req->width );
    }

    return total;
}


/*
 * PCI, through the HAL, which shares its lock with everybody else. Only the
 * first 256 bytes: some HALs wrap around instead of failing after them.
 */
static unsigned int pci_access( struct dfddw_req_t *req ) {

    PCI_SLOT_NUMBER slot;
    ULONG bus = (ULONG)(req->addr >> 20) & 0xff;
    ULONG reg = (ULONG)req->addr & 0xfff;

    if( (req->addr >> 28) || ((reg + req->size) > 0x100) ) {

        return 0;
    }

    slot.u.AsULONG = 0;
    slot.u.bits.DeviceNumber = (ULONG)(req->addr >> 15) & 0x1f;
    slot.u.bits.FunctionNumber = (ULONG)(req->addr >> 12) & 0x07;

    return req->write ? HalSetBusDataByOffset( PCIConfiguration, bus, slot.u.AsULONG, req->data, reg, req->size )
                      : HalGetBusDataByOffset( PCIConfiguration, bus, slot.u.AsULONG, req->data, reg, req->size );
}


/*
 * I/O ports and CMOS
 */
static unsigned int io_access( struct dfddw_req_t *req ) {

    uint32_t value = 0;
    unsigned int i;

    if( req->addr > 0xffff ) {

        return 0;
    }

    for( i = 0 ; i < req->size ; i += req->width ) {

        if( req->write ) {

            RtlCopyMemory( &value, req->data + i, req->width );
            x86_out( value, (uint16_t)(req->addr + i), req->width );
        }
        else {

            value = x86_in( (uint16_t)(req->addr + i), req->width );
            RtlCopyMemory( req->data + i, &value, req->width );
        }
    }

    return req->size;
}


static unsigned int cmos_access( struct dfddw_req_t *req ) {

    unsigned int i;
    KIRQL irql;

    if( (req->addr + req->size) > 0x100 ) {

        return 0;
    }

    for( i = 0 ; i < req->size ; i++ ) {

        // Nothing on this CPU may come between index and data
        KeRaiseIrql( HIGH_LEVEL, &irql );
        x86_outb( (uint8_t)(req->addr + i), CMOS_ADDR_PORT );
        if( req->write ) {

            x86_outb( req->data[ i ], CMOS_DATA_PORT );
        }
        else {

            req->data[ i ] = x86_inb( CMOS_DATA_PORT );
        }

        // Bit 7 of the index masks NMI, do not leave it set
        x86_outb( 0x0d, CMOS_ADDR_PORT );
        x86_inb( CMOS_DATA_PORT );
        KeLowerIrql( irql );
    }

    return req->size;
}


/*
 * MSRs. One that does not exist raises an exception. As the compiler knows no
 * __try, this registers the handler itself. It goes on at dfdd_msr_failed.
 */
int dfdd_msr_try( int write, unsigned int idx, unsigned long long *value );
extern const char dfdd_msr_failed[];


EXCEPTION_DISPOSITION dfdd_msr_fault( EXCEPTION_RECORD *record, void *frame, CONTEXT *context, void *dispatcher ) {

    (void)record;
    (void)frame;
    (void)dispatcher;

#ifdef __x86_64__
    context->Rip = (ULONG_PTR)dfdd_msr_failed;
#else
    context->Eip = (ULONG_PTR)dfdd_msr_failed;
#endif
    return ExceptionContinueExecution;
}


#ifdef __x86_64__
__asm__( ".text\n"
         ".globl dfdd_msr_try\n"
         ".globl dfdd_msr_failed\n"
         ".def dfdd_msr_try; .scl 2; .type 32; .endef\n"
         ".seh_proc dfdd_msr_try\n"
         "dfdd_msr_try:\n"
         "    .seh_handler dfdd_msr_fault, @except\n"
         "    .seh_endprologue\n"
         "    movl %ecx, %r10d\n"
         "    movl %edx, %ecx\n"
         "    testl %r10d, %r10d\n"
         "    jnz 1f\n"
         "    rdmsr\n"
         "    movl %eax, (%r8)\n"
         "    movl %edx, 4(%r8)\n"
         "    xorl %eax, %eax\n"
         "    ret\n"
         "1:\n"
         "    movl (%r8), %eax\n"
         "    movl 4(%r8), %edx\n"
         "    wrmsr\n"
         "    xorl %eax, %eax\n"
         "    ret\n"
         "dfdd_msr_failed:\n"
         "    movl $1, %eax\n"
         "    ret\n"
         "    .seh_endproc\n" );
#else
__asm__( ".text\n"
         ".globl _dfdd_msr_try\n"
         ".globl _dfdd_msr_failed\n"
         "_dfdd_msr_try:\n"
         "    pushl %edi\n"
         "    pushl $_dfdd_msr_fault\n"
         "    pushl %fs:0\n"
         "    movl %esp, %fs:0\n"
         "    movl 20(%esp), %ecx\n"
         "    movl 24(%esp), %edi\n"
         "    cmpl $0, 16(%esp)\n"
         "    jne 1f\n"
         "    rdmsr\n"
         "    movl %eax, (%edi)\n"
         "    movl %edx, 4(%edi)\n"
         "    xorl %eax, %eax\n"
         "    jmp 2f\n"
         "1:\n"
         "    movl (%edi), %eax\n"
         "    movl 4(%edi), %edx\n"
         "    wrmsr\n"
         "    xorl %eax, %eax\n"
         "2:\n"
         "    popl %fs:0\n"
         "    addl $4, %esp\n"
         "    popl %edi\n"
         "    ret\n"
         "_dfdd_msr_failed:\n"
         "    movl $1, %eax\n"
         "    jmp 2b\n" );
#endif


static unsigned int msr_access( struct dfddw_req_t *req ) {

    unsigned int cpu = (unsigned int)(req->addr >> 32);
    unsigned long long value;
    int failed;

    if( (req->size != 8) || (cpu >= (sizeof( KAFFINITY ) * 8))
        || !(KeQueryActiveProcessors() & ((KAFFINITY)1 << cpu)) ) {

        return 0;
    }

    RtlCopyMemory( &value, req->data, 8 );
    KeSetSystemAffinityThread( (KAFFINITY)1 << cpu );
    failed = dfdd_msr_try( req->write, (unsigned int)req->addr, &value );
    KeRevertToUserAffinityThread();

    if( failed ) {

        return 0;
    }

    RtlCopyMemory( req->data, &value, 8 );
    return 8;
}


/*
 * Requests
 */
static NTSTATUS complete( PIRP irp, NTSTATUS status, ULONG_PTR len ) {

    irp->IoStatus.Status = status;
    irp->IoStatus.Information = len;
    IoCompleteRequest( irp, IO_NO_INCREMENT );
    return status;
}


static NTSTATUS NTAPI dfdd_create( PDEVICE_OBJECT device, PIRP irp ) {

    LUID luid;

    (void)device;
    luid.LowPart = SE_LOAD_DRIVER_PRIVILEGE;
    luid.HighPart = 0;

    return complete( irp, SeSinglePrivilegeCheck( luid, irp->RequestorMode ) ? STATUS_SUCCESS
                                                                            : STATUS_ACCESS_DENIED, 0 );
}


static NTSTATUS NTAPI dfdd_close( PDEVICE_OBJECT device, PIRP irp ) {

    (void)device;
    return complete( irp, STATUS_SUCCESS, 0 );
}


static NTSTATUS NTAPI dfdd_ioctl( PDEVICE_OBJECT device, PIRP irp ) {

    PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation( irp );
    struct dfddw_req_t *req = irp->AssociatedIrp.SystemBuffer;

    (void)device;

    if( sp->Parameters.DeviceIoControl.IoControlCode != DFDDW_IOCTL ) {

        return complete( irp, STATUS_INVALID_DEVICE_REQUEST, 0 );
    }

    if( (sp->Parameters.DeviceIoControl.InputBufferLength != sizeof( *req ))
        || (sp->Parameters.DeviceIoControl.OutputBufferLength != sizeof( *req ))
        || !req->size || (req->size > DFDDW_DATA_SIZE) || (req->write > 1)
        || ((req->width != 1) && (req->width != 2) && (req->width != 4))
        || ((req->addr | req->size) & (req->width - 1)) ) {

        return complete( irp, STATUS_INVALID_PARAMETER, 0 );
    }

    switch( req->space ) {

        case DFDDW_VERSION_CHECK:   req->addr = DFDDW_VERSION;          break;
        case DFDDW_PCI:             req->size = pci_access( req );      break;
        case DFDDW_MEM:             req->size = mem_access( req );      break;
        case DFDDW_IO:              req->size = io_access( req );       break;
        case DFDDW_CMOS:            req->size = cmos_access( req );     break;
        case DFDDW_MSR:             req->size = msr_access( req );      break;
        default:                    return complete( irp, STATUS_INVALID_PARAMETER, 0 );
    }

    return complete( irp, STATUS_SUCCESS, sizeof( *req ) );
}


static VOID NTAPI dfdd_unload( PDRIVER_OBJECT driver ) {

    UNICODE_STRING link = RTL_CONSTANT_STRING( L"\\DosDevices\\dfdd" );

    IoDeleteSymbolicLink( &link );
    IoDeleteDevice( driver->DeviceObject );
}


NTSTATUS NTAPI DriverEntry( PDRIVER_OBJECT driver, PUNICODE_STRING path ) {

    UNICODE_STRING name = RTL_CONSTANT_STRING( L"\\Device\\dfdd" );
    UNICODE_STRING link = RTL_CONSTANT_STRING( L"\\DosDevices\\dfdd" );
    UNICODE_STRING copy = RTL_CONSTANT_STRING( L"MmCopyMemory" );
    UNICODE_STRING map = RTL_CONSTANT_STRING( L"MmMapIoSpaceEx" );
    PDEVICE_OBJECT device;
    NTSTATUS status;

    (void)path;

    phys_limit = get_phys_limit();
    copy_memory = (CopyMemory_t)MmGetSystemRoutineAddress( &copy );
    map_io_space_ex = (MapIoSpaceEx_t)MmGetSystemRoutineAddress( &map );

    driver->MajorFunction[ IRP_MJ_CREATE ] = dfdd_create;
    driver->MajorFunction[ IRP_MJ_CLOSE ] = dfdd_close;
    driver->MajorFunction[ IRP_MJ_DEVICE_CONTROL ] = dfdd_ioctl;
    driver->DriverUnload = dfdd_unload;

    status = IoCreateDevice( driver, 0, &name, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN, FALSE, &device );
    if( !NT_SUCCESS( status ) ) {

        return status;
    }

    status = IoCreateSymbolicLink( &link, &name );
    if( !NT_SUCCESS( status ) ) {

        IoDeleteDevice( device );
    }

    return status;
}
