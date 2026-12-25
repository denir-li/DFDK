# Linux Firmware Debug Kit (lfdk)

Fork to fix for Ubuntu 24.04 LTS (Kernel 6.8), how to use:

1. sudo apt-get -y install libncurses5-dev
2. make -C lfdk
3. sudo lfdk/lfdk

This needs no kernel module, so nothing has to be rebuilt after a kernel update.
The lfdd driver is optional and used when it is loaded, see [Linux](#linux).

If you have any questions, please feel free to contact me by E-Mail - Denir Li (<denir.li@gmail.com>).


## Platforms

The screens are shared; each platform only provides the functions in `lfdk/hal.h`.

| Platform | Build | Needs | Status |
|---|---|---|---|
| Linux | `make -C lfdk` | root; `lfdd_drv.ko` from the same version is optional | tested on kernel 6.8 in QEMU |
| FreeBSD | `make -C lfdk freebsd` | root, `kern.securelevel` 0 or lower; no driver to build | tested on 14.2 amd64 in QEMU |
| Haiku | `make -C lfdk haiku` | `pkgman install ncurses6_devel`; uses the system's `poke` driver | tested on R1/beta5 x86_64 in QEMU |
| UEFI x64 | `make -C lfdk uefi` | `gnu-efi`, `gcc-mingw-w64-x86-64` | prototype, tested with OVMF |
| BIOS, no OS | `make -C lfdk multiboot` | `gcc` with `-m32`; GRUB or another Multiboot loader | tested with GRUB 2.12 in QEMU |
| DOS | `make -C lfdk dos` | DJGPP; CWSDPMI.EXE or another DPMI host to run | prototype, compiles, not yet run |

FreeBSD reads `pci.ids` from the `pciids` package, or else `pci_vendors` from the base system.
Haiku looks for `pci.ids` in the current directory (`-n` names another file); start the
program in `lfdk/` to use the copy there. The PCIe extended configuration space on Haiku
needs a BIOS boot: it is found through the ACPI tables in the BIOS area.

UEFI looks for `pci.ids` in the root of the volume it was started from, DOS in the directory of `lfdk.exe`.

## Linux

`lfdk` uses `/dev/lfdd` if it exists. `-d none` ignores it. The difference:

| | without lfdd | without lfdd, lockdown | with lfdd |
|---|---|---|---|
| PCI configuration space, read | yes | yes | yes |
| PCI configuration space, write | yes | no | yes |
| I/O ports, CMOS | yes | no | yes |
| MMIO, ROM | yes | no | yes |
| System RAM, read | yes | yes | yes |
| System RAM, write | no | no | yes |

* When the kernel refuses an access, the screen says so; the bytes then show as `FF`.
* Lockdown is usually switched on by Secure Boot. It also refuses modules that are not signed with an enrolled key.
* Kernels with `CONFIG_IO_STRICT_DEVMEM` refuse MMIO that a driver is using. Boot with `iomem=relaxed` to allow it.
* Without lfdd only the PCI devices known to the kernel are listed. `echo 1 > /sys/bus/pci/rescan` looks for new ones.

To build and load the driver: `make`, then `sudo insmod bin/lfdd_drv.ko`.

## Starting from GRUB (UEFI)

Copy `lfdk.efi` to `EFI/lfdk/` on a FAT partition and `pci.ids` to the root of the same
partition. Add this to `/etc/grub.d/40_custom`, then run `sudo update-grub`:

```
menuentry "LFDK" {
    insmod chain
    search --no-floppy --file --set=root /EFI/lfdk/lfdk.efi
    chainloader /EFI/lfdk/lfdk.efi
}
```

`Q` returns to the GRUB menu. Secure Boot has to be off, unless `lfdk.efi` is signed with
an enrolled key. This needs a UEFI boot, see below for a BIOS.

## Starting from GRUB (BIOS)

Copy `lfdk.elf` and `pci.ids` to `/boot`. If `/boot` is a partition of its own, leave
`/boot` out of the paths below.

```
menuentry "LFDK" {
    search --no-floppy --file --set=root /boot/lfdk.elf
    multiboot2 /boot/lfdk.elf
    module2 /boot/pci.ids
}
```

It also has a Multiboot 1 header for `multiboot` and `module`.

* It runs without an OS, in VGA text mode.
* A USB keyboard needs the legacy USB support of the BIOS.
* `Q` restarts the computer, as there is no way back to GRUB.
* Memory above 4GB needs a CPU with PAE.

### Serial console

Add `console=ttyS0,115200` after `lfdk.elf`:

```
    multiboot2 /boot/lfdk.elf console=ttyS0,115200
```

* `ttyS0` to `ttyS3` are 3F8, 2F8, 3E8 and 2E8. For any other port give its I/O address, such as `console=0x3e0,115200`. UARTs that only have memory mapped registers are not supported.
* 8N1, no flow control. The default speed is 115200.
* The terminal has to be ANSI/VT100 compatible, with 80x25 characters or more. VGA and the PS/2 keyboard keep working next to it.
* Ctrl-L redraws the screen, for a terminal that was connected later.
* Switch the console redirection of the BIOS off after POST if both write to the same port.

## Keys

* `P` PCI list, `M` memory, `I` I/O ports, `O` CMOS, `Q` quit
* Arrows move, hex digits and Enter write a byte, PgUp/PgDn change device or address
* `[` and `]` select the 256-byte page of the PCIe extended configuration space (PCI device screen)

## Source:
* v0.1.0 - <http://sourceforge.net/projects/lfdk/> ,  [ioctl](https://git.kernel.org/cgit/linux/kernel/git/torvalds/linux.git/commit/?id=b19dd42faf413b4705d4adb38521e82d73fa4249 "Kernel 2.6.36") was removed in Kernel 2.6.36, reference from <http://blog.xuite.net/meloscheng/note/62155264> and <http://blog.chinaunix.net/uid-20543672-id-3015637.html> to fix lfdd/lfdd.c.
* v2.0.0 - <https://github.com/merckhung/lfdk1> , use unlocked_ioctl to replace ioctl in lfdd/lfdd.c and added new features.
* Firmware Debug Kit (FDK) - <https://github.com/merckhung/fdk> , it's Network Client-Server architecture and exchanging network packets with each other. <https://sites.google.com/site/merckhung/Home/firmwaredebugkit>

PS. The original author: Merck Hung (<merckhung@gmail.com>). This software is licensed under the terms of the **GNU General Public License version 2**, as published by the Free Software Foundation, and may be copied, distributed, and modified under those terms.

## Reference:
* <https://github.com/acelan/lfdk> : [asm/system.h](https://git.kernel.org/cgit/linux/kernel/git/torvalds/linux.git/commit/?id=f05e798ad4c09255f590f5b2c00a7ca6c172f983 "Kernel 3.4") was removed in Kernel 3.4
* copy_to_user() & copy_from_user() moved to [linux/uaccess.h](https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/tree/include/linux/uaccess.h?h=linux-4.12.y#n78 "Kernel 4.12") from Kernel 4.12
* <https://github.com/DesmondWu/lfdk1>
* <https://github.com/fcwu/lfdk>
* <http://rickey-nctu.blogspot.tw/2013/07/linux-firmware-debug-kit-on-ubuntu.html>
* <https://github.com/WadeChenX/lfdk2>
* <https://github.com/pciutils/pciids>
