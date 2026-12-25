# Linux Firmware Debug Kit (lfdk)

Fork to fix for Ubuntu 24.04 LTS (Kernel 6.8), how to use:

1. sudo apt-get -y install libncurses5-dev
2. make
3. sudo insmod bin/lfdd_drv.ko
4. sudo bin/lfdk

If you have any questions, please feel free to contact me by E-Mail - Denir Li (<denir.li@gmail.com>).


## Platforms

The screens are shared; each platform only provides the functions in `lfdk/hal.h`.

| Platform | Build | Needs | Status |
|---|---|---|---|
| Linux | `make` | `lfdd_drv.ko` from the same version | tested on kernel 6.8 in QEMU |
| FreeBSD | `make -C lfdk freebsd` | root, `kern.securelevel` 0 or lower; no driver to build | tested on 14.2 amd64 in QEMU |
| Haiku | `make -C lfdk haiku` | `pkgman install ncurses6_devel`; uses the system's `poke` driver | tested on R1/beta5 x86_64 in QEMU |
| UEFI x64 | `make -C lfdk uefi` | `gnu-efi`, `gcc-mingw-w64-x86-64` | prototype, tested with OVMF |
| DOS | `make -C lfdk dos` | DJGPP; CWSDPMI.EXE or another DPMI host to run | prototype, compiles, not yet run |

FreeBSD reads `pci.ids` from the `pciids` package, or else `pci_vendors` from the base system.
Haiku looks for `pci.ids` in the current directory (`-n` names another file); start the
program in `lfdk/` to use the copy there. The PCIe extended configuration space on Haiku
needs a BIOS boot: it is found through the ACPI tables in the BIOS area.

UEFI looks for `pci.ids` in the root of the volume it was started from, DOS in the directory of `lfdk.exe`.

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
