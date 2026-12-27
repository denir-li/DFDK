# Denir Firmware Debug Kit (DFDK)

English | [正體中文](README.zh-TW.md)

A text mode tool to look at and change the hardware of x86 computers, for firmware debugging.
It runs on Linux, FreeBSD, Haiku, Windows, UEFI, DOS and without an operating system.

DFDK is a fork of [LFDK (Linux Firmware Debug Kit)](https://sourceforge.net/projects/lfdk/) by
Merck Hung, continued from <https://github.com/denir-li/lfdk2>. Version 0.9: tested in emulators,
not yet on real hardware.

## Quick start (Linux)

1. sudo apt-get -y install libncurses5-dev
2. make -C dfdk
3. sudo dfdk/dfdk

This needs no kernel module, so nothing has to be rebuilt after a kernel update.
The dfdd driver is optional and used when it is loaded, see [Linux](#linux).

Denir Li (<denir-li@users.noreply.github.com>). This address cannot receive mail, so if you have any questions or found a bug, please open an issue: <https://github.com/denir-li/dfdk/issues>


## Screenshots

| | |
|---|---|
| ![PCI devices, with names from pci.ids](docs/screenshots/pci-list.png)<br>PCI devices, with names from pci.ids | ![Configuration space of a device](docs/screenshots/pci-registers.png)<br>Configuration space of a device |
| ![The same decoded, as with lspci -vvv](docs/screenshots/pci-decoded.png)<br>The same decoded, as with `lspci -vvv` | ![Physical memory, after finding a text](docs/screenshots/memory.png)<br>Physical memory, after finding a text |
| ![ACPI tables and SMBIOS structures](docs/screenshots/tables.png)<br>ACPI tables and SMBIOS structures | ![The known MSRs of a CPU](docs/screenshots/msr.png)<br>The known MSRs of a CPU |
| ![Memory modules on the SMBus](docs/screenshots/smbus.png)<br>Memory modules on the SMBus | ![The watchdog of the chipset (TCO)](docs/screenshots/tco.png)<br>The watchdog of the chipset (TCO) |
| ![UEFI variables, on UEFI itself](docs/screenshots/uefi-variables.png)<br>UEFI variables, on UEFI itself | ![Compared with a saved copy: what changed is marked](docs/screenshots/compare.png)<br>Compared with a saved copy: what changed is marked |

Taken in QEMU, started by a Multiboot loader and, for the variables, from UEFI.
The contents of the memory modules are an example.


## Platforms

The screens are shared; each platform only provides the functions in `dfdk/hal.h`.

| Platform | Build | Needs | Status |
|---|---|---|---|
| Linux | `make -C dfdk` | root; `dfdd_drv.ko` from the same version is optional | tested on kernel 6.8 in QEMU |
| FreeBSD | `make -C dfdk freebsd` | root, `kern.securelevel` 0 or lower; no driver to build | tested on 14.2 amd64 in QEMU |
| Haiku | `make -C dfdk haiku` | `pkgman install ncurses6_devel`; uses the system's `poke` driver | tested on R1/beta5 x86_64 in QEMU |
| Windows x64 | `make -C dfdk windows` | `gcc-mingw-w64-x86-64`; administrator, `dfdd.sys` signed by yourself | 32-bit build tested on ReactOS 0.4.16 in QEMU, 64-bit build not yet run |
| UEFI x64 | `make -C dfdk uefi` | `gnu-efi`, `gcc-mingw-w64-x86-64` | prototype, tested with OVMF |
| BIOS, no OS | `make -C dfdk multiboot` | `gcc` with `-m32`; GRUB or another Multiboot loader | tested with GRUB 2.12 in QEMU |
| DOS | `make -C dfdk dos` | DJGPP; CWSDPMI.EXE or another DPMI host to run | tested on FreeDOS 1.1 with CWSDPMI r7 in QEMU |

FreeBSD reads `pci.ids` from the `pciids` package, or else `pci_vendors` from the base system.
Haiku looks for `pci.ids` in the current directory (`-n` names another file); start the
program in `dfdk/` to use the copy there. The PCIe extended configuration space on Haiku
needs a BIOS boot: it is found through the ACPI tables in the BIOS area.

UEFI looks for `pci.ids` in the root of the volume it was started from, DOS in the directory of `dfdk.exe`.

## Linux

`dfdk` uses `/dev/dfdd` if it exists. `-d none` ignores it. The difference:

| | without dfdd | without dfdd, lockdown | with dfdd |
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
* dfdd refuses to write to pages that the kernel keeps read only, such as its own code. Trying it would stop the system.
* Without dfdd only the PCI devices known to the kernel are listed. `echo 1 > /sys/bus/pci/rescan` looks for new ones.

To build and load the driver: `make`, then `sudo insmod bin/dfdd_drv.ko`.

## Windows

`dfdk.exe` loads `dfdd.sys` from its own directory and removes it when it ends. `pci.ids`
belongs there too. Run it as administrator. The driver only opens for processes with the
privilege to load drivers, so other users cannot get at the hardware through it.

Windows x64 only loads signed drivers. For a **test computer**, sign it yourself:

1. `powershell -ExecutionPolicy Bypass -File sign.ps1`
2. Switch Secure Boot off in the firmware setup.
3. `bcdedit /set testsigning on` as administrator, then restart. With BitLocker, have the recovery key at hand.

`bcdedit /set testsigning off` goes back. To sign on Linux instead:

```
openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 \
    -subj "/CN=DFDK Test Signing" -addext "extendedKeyUsage=codeSigning"
osslsigncode sign -h sha256 -certs cert.pem -key key.pem -in dfdd.sys -out signed.sys
```

Windows refuses to map some addresses, such as its own page tables. The screen then says so.

### Windows PE

`winpe.cmd` makes media that start `dfdk` directly, and leaves the Windows on the computer
alone. It needs the Windows ADK with the Windows PE add-on. As administrator, in the
"Deployment and Imaging Tools Environment":

```
winpe.cmd /iso C:\winpe-dfdk C:\dfdk.iso
winpe.cmd /ufd C:\winpe-dfdk E:
```

`/ufd` **erases** the USB drive. The driver gets signed and test signing is enabled on the
media, but Secure Boot still has to be off.

A 32-bit version: `make -C dfdk -B windows WIN_CC=i686-w64-mingw32-gcc`.

## Starting from GRUB (UEFI)

Copy `dfdk.efi` to `EFI/dfdk/` on a FAT partition and `pci.ids` to the root of the same
partition. Add this to `/etc/grub.d/40_custom`, then run `sudo update-grub`:

```
menuentry "DFDK" {
    insmod chain
    search --no-floppy --file --set=root /EFI/dfdk/dfdk.efi
    chainloader /EFI/dfdk/dfdk.efi
}
```

`Q` returns to the GRUB menu. Secure Boot has to be off, unless `dfdk.efi` is signed with
an enrolled key. This needs a UEFI boot, see below for a BIOS.

## Starting from GRUB (BIOS)

Copy `dfdk.elf` and `pci.ids` to `/boot`. If `/boot` is a partition of its own, leave
`/boot` out of the paths below.

```
menuentry "DFDK" {
    search --no-floppy --file --set=root /boot/dfdk.elf
    multiboot2 /boot/dfdk.elf
    module2 /boot/pci.ids
}
```

It also has a Multiboot 1 header for `multiboot` and `module`.

* SYSLINUX and ISOLINUX start it too: `KERNEL mboot.c32` and `APPEND /dfdk.elf --- /pci.ids`
* It runs without an OS, in VGA text mode.
* A USB keyboard needs the legacy USB support of the BIOS.
* `Q` restarts the computer, as there is no way back to GRUB.
* Memory above 4GB needs a CPU with PAE.

### Serial console

Add `console=ttyS0,115200` after `dfdk.elf`:

```
    multiboot2 /boot/dfdk.elf console=ttyS0,115200
```

* `ttyS0` to `ttyS3` are 3F8, 2F8, 3E8 and 2E8. For any other port give its I/O address, such as `console=0x3e0,115200`. UARTs that only have memory mapped registers are not supported.
* 8N1, no flow control. The default speed is 115200.
* The terminal has to be ANSI/VT100 compatible, with 80x25 characters or more. VGA and the PS/2 keyboard keep working next to it.
* Ctrl-L redraws the screen, for a terminal that was connected later.
* Switch the console redirection of the BIOS off after POST if both write to the same port.

## One file without any others

| Platform | Command | Result |
|---|---|---|
| Linux | `make -C dfdk static` | `dfdk`, static, with `pci.ids` and common terminal descriptions inside |
| FreeBSD | `make -C dfdk freebsd-static` | `dfdk-freebsd`, static, with `pci.ids` inside |
| Windows | `dfdk.exe -p single.exe` | a copy of `dfdk.exe` with `dfdd.sys` and `pci.ids` inside; no compiler needed |
| UEFI, BIOS, DOS, Haiku | add `EMBED=1`, as in `make -C dfdk -B uefi EMBED=1` | `pci.ids` inside |

* A `pci.ids` file is still preferred if there is one.
* Windows: sign `dfdd.sys` **before** `-p`. While `dfdk` runs, the driver is unpacked to `System32\drivers`.
* Build the FreeBSD version on the oldest release it has to run on. It uses the terminal database of the base system.
* On Haiku the system library is always shared, and `ncurses6` has to be installed. DOS still needs a DPMI host.

## Keys

* `P` PCI list, `M` memory, `I` I/O ports, `O` CMOS, `R` MSRs, `T` ACPI and SMBIOS tables, `U` SMBus and memory modules, `V` UEFI variables, `K` chips (Super I/O, index and data ports, TCO watchdog), `H` help, `Q` quit
* `L` on the PCI screens shows what the registers of a device mean, see below
* `/` finds something, see below
* `S` saves, `X` compares with what was saved, `N` goes to the next difference, see below
* `W` or `F7` changes the width of one access: 8, 16, 32 bits. Reads and writes use exactly that width, which many MMIO registers require. CMOS is always 8 bits, the PCI configuration space is always read with 32 bits.
* Arrows move, hex digits and Enter write a value. Backspace corrects it, Esc or any other key drops it.
* PgUp/PgDn change device or address
* `[` and `]` select the 256-byte page of the PCIe extended configuration space (PCI device screen). Up and Down go on into the neighbouring page.

The number above the row labels is the offset or address of the cursor (its lower 16 bits). `*` in the PCI list marks PCI Express devices.

### PCI registers decoded

`L` in the PCI list or on the screen of a device shows its registers in the format of `lspci -vvv`: control and status, address ranges, bridge windows and all capabilities, such as MSI, link speed and width, slot, AER, ACS, SR-IOV, L1 substates or DPC. It is read again every second. `[` and `]` go to the previous and next device, `/` finds text, `S` saves it to a text file. `L` or Esc goes back to the registers.

* The capabilities are decoded by the code of lspci itself, from the PCI Utilities. See `dfdk/pciutils/README`.
* Nothing is written to the device. So the sizes of the address ranges and the vital product data (VPD) are missing.
* What only an operating system knows is missing too: driver, IOMMU group, NUMA node, and the interrupts that MSI uses.
* The extended capabilities, such as AER, need the 4KB configuration space. Where the system does not give access to it, they are left out.
* To compare, use `X` with the registers.

### MSRs

16 MSRs from the address on. `L` switches to a list of well-known ones, `[` and `]` change the CPU, a value of up to 64 bits is written with Enter. `--------` means that the CPU or the system refuses to read it. **Writing a wrong value can hang the machine at once.**

* Linux: with dfdd, or with `modprobe msr`. In lockdown mode the module msr only reads.
* FreeBSD: `kldload cpuctl`
* UEFI and BIOS versions: only the first CPU
* Not on Haiku, and not on DOS, where a DPMI program has no right to do it

### Tables

ACPI tables and SMBIOS structures with their addresses. Enter shows one on the memory screen. On Windows and Haiku they are only found on machines started by a BIOS. In lockdown mode Linux needs dfdd.

### SMBus and memory modules

`U` looks for memory modules (addresses 50h to 57h) and shows type, size and part number. Enter shows the SPD bytes. To see the 256 registers of any other device, enter its address in hex and press Enter.

* It never changes the contents of a device. To reach all of a DDR4 or DDR5 SPD it has to select pages, and puts the page back afterwards.
* Reading can still have an effect on a few devices, so other addresses are only read when you ask for them.
* Only the SMBus controller of Intel chipsets (I/O mapped). It has to be switched on by the firmware.
* Servers often connect the modules to the memory controller of the CPU or to the BMC. They cannot be seen here.
* If the chipset blocks writes to 50h-57h, only the first 128 bytes of a DDR5 module can be read.

### Chips: Super I/O, index and data ports

`K` shows a list. Nothing is accessed before Enter.

* **Super I/O at 2Eh or 4Eh**: finds chips of Nuvoton/Winbond, ITE, Fintek, SMSC/Microchip, NSC, and the one in ASPEED BMCs, and shows the 256 registers of one logical device. `[` and `]` go to the next one. Address, IRQ and whether it is active are shown next to them.
* **Index and data port**: any other pair, such as 295h/296h of a hardware monitor. Enter the index port in hex, the data port is the one after it.
* Values can be changed as in the other screens, one byte at a time. `S`, `X`, `N` and `/` work too.

To find a chip, the known keys are written to the port. After each access the chip is closed again and the selected device put back. Register AAh of a Super I/O chip is not accessed, as this number closes many of them.

**A driver of the operating system can use the same ports at the same time**, for example the one for the hardware monitor. Unload it first if the values are to be trusted.

### TCO watchdog

Also under `K`: the watchdog in Intel chipsets, explained as text and read every second. It shows whether the timer runs, how much is left, and whether the computer restarts at the end (NO_REBOOT). Nothing is written.

* From the first ICH to the current PCHs, and Atom C2000/C3000
* On the 100 and 200 series and C3000 NO_REBOOT is hidden behind the P2SB bridge and shown as unknown
* If the operating system has a driver for it (`iTCO_wdt`, `ichwd`), this shows whether that works

### UEFI variables

`V` lists the variables, Enter shows the contents. **They are read only, on purpose**: a wrong variable can keep a computer from starting. NV, BS, RT and AU stand for non-volatile, boot service access, runtime access and authenticated write.

* UEFI version: all variables. An operating system only gets those with runtime access.
* Linux: `/sys/firmware/efi/efivars` has to be mounted, which distributions do
* FreeBSD: `/dev/efi`, if necessary after `kldload efirt`
* Windows: 8 or later, on a computer started by UEFI
* Not on Haiku, DOS and the BIOS version

### Finding

| Screen | Enter after `/` |
|---|---|
| Lists | part of a name or number, such as `82574` or `mcfg` |
| Others | bytes in hex, such as `de ad be ef`, or text after an apostrophe, such as `'RSD PTR` |

Upper and lower case are the same. The search begins after the cursor. In memory it ends after 16MB; `/` and Enter go on from there. **Searching memory reads all of it, also device registers on the way.**

### Saving and comparing

`S` writes an exact copy to the current directory (UEFI: to the root of the volume `dfdk.efi` was started from). Names come from the address:

| Screen | File | Contents |
|---|---|---|
| PCI list | `01_00_0.PCI` and so on | configuration space, one file for each device |
| PCI device | `01_00_0.PCI` | the same for one device |
| PCI device, decoded | `01_00_0.TXT` | text as from `lspci -vvv` |
| Memory | `FD000000.MEM` | as many bytes as you enter |
| I/O | `0300.IO` | 256 ports |
| CMOS | `CMOS.BIN` | 256 bytes |
| UEFI variables | `BootOrder_8BE4DF61.VAR` and so on | contents, one file for each variable, without the attributes |
| SMBus device | `SMBUS_50.BIN` | its registers, for a memory module the whole SPD |
| Super I/O | `2E_LD0B.SIO` | 256 registers of one logical device |
| Index and data port | `0295.IDX` | 256 registers |
| TCO watchdog | `TCO.TXT` | the text |
| MSRs | `CPU0.MSR` | the well-known MSRs of the CPU; 16 bytes each: number, valid, value |

`X` compares with the file for the same address and marks what is different. To see what a firmware setting does, save on the PCI list, change the setting, start again and press `X` there: changed devices get a `!`, and Enter opens one with the differences marked. The list of UEFI variables works the same way and has a `+` for variables that were not saved. Status registers and counters change by themselves.

The BIOS version has no files. It keeps one copy of up to 64KB in memory until it ends.

Saving memory reads it with the width that is set. Reading some device registers changes them.

## History

The versions of LFDK before the fork:

* v0.1.0 - <http://sourceforge.net/projects/lfdk/> ,  [ioctl](https://git.kernel.org/cgit/linux/kernel/git/torvalds/linux.git/commit/?id=b19dd42faf413b4705d4adb38521e82d73fa4249 "Kernel 2.6.36") was removed in Kernel 2.6.36, reference from <http://blog.xuite.net/meloscheng/note/62155264> and <http://blog.chinaunix.net/uid-20543672-id-3015637.html> to fix dfdd/dfdd.c.
* v2.0.0 - <https://github.com/merckhung/lfdk1> , use unlocked_ioctl to replace ioctl in dfdd/dfdd.c and added new features.
* Firmware Debug Kit (FDK) - <https://github.com/merckhung/fdk> , it's Network Client-Server architecture and exchanging network packets with each other. <https://sites.google.com/site/merckhung/Home/firmwaredebugkit>

PS. The original author: Merck Hung (<merckhung@gmail.com>). This software is licensed under the terms of the **GNU General Public License version 2**, as published by the Free Software Foundation, and may be copied, distributed, and modified under those terms.

## Reference:
* <https://github.com/acelan/lfdk> : [asm/system.h](https://git.kernel.org/cgit/linux/kernel/git/torvalds/linux.git/commit/?id=f05e798ad4c09255f590f5b2c00a7ca6c172f983 "Kernel 3.4") was removed in Kernel 3.4
* copy_to_user() & copy_from_user() moved to [linux/uaccess.h](https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/tree/include/linux/uaccess.h?h=linux-4.12.y#n78 "Kernel 4.12") from Kernel 4.12
* <https://github.com/DesmondWu/lfdk1>
* <https://github.com/fcwu/lfdk>
* <http://rickey-nctu.blogspot.tw/2013/07/linux-firmware-debug-kit-on-ubuntu.html>
* <https://github.com/WadeChenX/lfdk2> : 16 and 32 bit access, cursor offset, Backspace, PCIe mark and paging with the arrows follow the example of this fork
* <https://github.com/pciutils/pciids>
* <https://github.com/pciutils/pciutils> : the code of lspci in `dfdk/pciutils/`, Copyright (c) Martin Mares and others, GNU GPL version 2 or later
* <https://github.com/coreboot/coreboot/tree/main/util/superiotool>, and the Linux drivers nct6775, f71882fg, it87, lpc_ich, i2c-i801 and iTCO_wdt: how to recognize Super I/O chips and where the TCO registers are. No code of them is used.
* <https://ruexe.blogspot.com/> : RU, the example for the MSR, table, save, SMBus and UEFI variable functions. No code of it is used.
