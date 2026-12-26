# Linux (default):  make
# FreeBSD:          make freebsd  (on FreeBSD)
# Haiku x86_64:     make haiku    (on Haiku, needs ncurses6_devel)
# DOS (DJGPP):      make dos
# UEFI x64:         make uefi     (needs gnu-efi headers and MinGW-w64)
# BIOS, from GRUB:  make multiboot
# Windows x64:      make windows  (needs MinGW-w64, with its ddk headers)
#   32-bit:         make windows WIN_CC=i686-w64-mingw32-gcc
#
# With EMBED=1 pci.ids gets built in, and on Linux and Haiku descriptions of
# common terminals too. For one file that runs without any other:
#   Linux: make static      FreeBSD: make freebsd-static
#   Windows: dfdk.exe -p, after dfdd.sys has been signed
#
# hal.h describes what a platform has to provide.

CROSS_COMPILE	=
CC		=   $(CROSS_COMPILE)gcc
CFLAGS		=   -O2 -g -Wall -Wextra
LDLIBS		=   -lncurses
STATIC_LIBS	=   -lncurses -ltinfo
BSD_CC		=   cc
HAIKU_INC	=   /boot/system/develop/headers/ncurses

DOS_CC		=   i586-pc-msdosdjgpp-gcc
DOS_CFLAGS	=   -O2 -Wall -Wextra

EFI_CC		=   x86_64-w64-mingw32-gcc
EFI_INC		=   /usr/include/efi
EFI_CFLAGS	=   -O2 -Wall -Wextra -ffreestanding -fshort-wchar -fno-stack-protector \
			-mno-red-zone -mno-stack-arg-probe \
			-I$(EFI_INC) -I$(EFI_INC)/x86_64
EFI_LDFLAGS	=   -nostdlib -shared -Wl,-Bsymbolic -Wl,--subsystem,10 -Wl,-e,efi_main

MB_CFLAGS	=   -m32 -march=i386 -mtune=generic -O2 -Wall -Wextra -ffreestanding -fno-pic -fno-stack-protector \
			-fcf-protection=none -fno-asynchronous-unwind-tables -mno-sse -mno-mmx
MB_LDFLAGS	=   -m32 -nostdlib -static -no-pie -Wl,--build-id=none -Wl,-z,max-page-size=4096 \
			-Wl,-z,noexecstack -Wl,--no-warn-rwx-segments -Wl,-T,multiboot/link.ld

WIN_CC		=   x86_64-w64-mingw32-gcc
WIN_CFLAGS	=   -O2 -Wall -Wextra -D_WIN32_WINNT=0x0601
# The ddk headers are next to windows.h, but not in the search path
WIN_DDK		=   $(dir $(shell printf '\043include <windows.h>\n' | $(WIN_CC) -M -x c - | tr ' ' '\n' | grep '/windows\.h$$'))ddk
WIN_ENTRY	=   $(if $(findstring i686,$(WIN_CC)),_DriverEntry@8,DriverEntry)
SYS_CFLAGS	=   $(WIN_CFLAGS) -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables -mno-stack-arg-probe
SYS_LDFLAGS	=   -nostdlib -Wl,--subsystem,native -Wl,-e,$(WIN_ENTRY) -Wl,--dynamicbase -Wl,--nxcompat

# Chosen by EMBED=1, in a way that BSD make understands too
EMBED_SRC_1	=   embed.c
EMBED_DEF_1	=   -DDFDK_EMBED
EMBED_TERM_1	=   posix/terms.c

CORE		=   dfdk.c tui.c format.c hexview.c pciids.c screen_pci.c pcitext.c screen_text.c screen_mem.c screen_msr.c screen_table.c screen_var.c screen_smbus.c screen_chip.c tco.c buffer.c find.c snapshot.c $(EMBED_SRC_$(EMBED))
DEFS		=   $(EMBED_DEF_$(EMBED))
POSIX_SRC	=   posix/curses.c $(EMBED_TERM_$(EMBED))
STATIC		=   EMBED=1 CFLAGS="-O2 -Wall -Wextra" LDFLAGS="-static -s"
HDRS		=   dfdk.h hal.h ../dfdd/dfdd.h x86/x86.h posix/posix.h haiku/poke.h linux/direct.h \
			pciutils/header.h pciutils/bitops.h pciutils/ls-caps.c pciutils/ls-ecaps.c pciutils/ls-caps-vendor.c

LINUX_SRC	=   $(POSIX_SRC) linux/hal.c linux/direct.c
FREEBSD_SRC	=   posix/curses.c freebsd/hal.c x86/io.c x86/cmos.c
HAIKU_SRC	=   $(POSIX_SRC) haiku/hal.c x86/nomsr.c x86/novars.c x86/io.c x86/cmos.c x86/ecam.c
BARE_SRC	=   x86/x86.c x86/ecam.c x86/io.c x86/cmos.c
MB_SRC		=   multiboot/start.S multiboot/main.c multiboot/serial.c x86/x86.c x86/ecam.c x86/cmos.c x86/msr.c x86/novars.c

all: dfdk
static:
	$(MAKE) -B dfdk $(STATIC) LDLIBS="$(STATIC_LIBS)"
freebsd-static:
	$(MAKE) -B dfdk-freebsd $(STATIC) LDLIBS="-lncursesw -ltinfow"
freebsd: dfdk-freebsd
haiku: dfdk-haiku
dos: dfdk.exe
uefi: dfdk.efi
multiboot: dfdk.elf
windows: windows/dfdk.exe windows/dfdd.sys

dfdk: $(CORE) $(LINUX_SRC) $(HDRS)
	$(CC) $(CFLAGS) $(DEFS) $(LDFLAGS) -o $@ $(CORE) $(LINUX_SRC) $(LDLIBS)

dfdk-freebsd: $(CORE) $(FREEBSD_SRC) $(HDRS)
	$(BSD_CC) $(CFLAGS) $(DEFS) $(LDFLAGS) -o $@ $(CORE) $(FREEBSD_SRC) $(LDLIBS)

dfdk-haiku: $(CORE) $(HAIKU_SRC) $(HDRS)
	$(CC) $(CFLAGS) $(DEFS) -I$(HAIKU_INC) $(LDFLAGS) -o $@ $(CORE) $(HAIKU_SRC) $(LDLIBS)

dfdk.exe: $(CORE) $(BARE_SRC) x86/nomsr.c x86/novars.c dos/main.c $(HDRS)
	$(DOS_CC) $(DOS_CFLAGS) $(DEFS) -s -o $@ $(CORE) $(BARE_SRC) x86/nomsr.c x86/novars.c dos/main.c

dfdk.efi: $(CORE) $(BARE_SRC) x86/msr.c uefi/main.c $(HDRS)
	$(EFI_CC) $(EFI_CFLAGS) $(DEFS) $(EFI_LDFLAGS) -s -o $@ $(CORE) $(BARE_SRC) x86/msr.c uefi/main.c

dfdk.elf: $(CORE) $(MB_SRC) multiboot/link.ld multiboot/serial.h $(HDRS)
	$(CC) $(MB_CFLAGS) $(DEFS) $(MB_LDFLAGS) -s -o $@ $(CORE) $(MB_SRC)

windows/dfdk.exe: $(CORE) windows/main.c x86/ecam.c ../dfdd/windows/dfddw.h $(HDRS)
	$(WIN_CC) $(WIN_CFLAGS) -static -s -o $@ $(CORE) windows/main.c x86/ecam.c

windows/dfdd.sys: ../dfdd/windows/dfdd.c ../dfdd/windows/dfddw.h x86/x86.h
	$(WIN_CC) $(SYS_CFLAGS) $(SYS_LDFLAGS) -isystem $(WIN_DDK) -s -o $@ $< -lntoskrnl -lhal

clean:
	rm -f *.o dfdk dfdk-freebsd dfdk-haiku dfdk.exe dfdk.efi dfdk.elf windows/dfdk.exe windows/dfdd.sys

.PHONY: all static freebsd freebsd-static haiku dos uefi multiboot windows clean
