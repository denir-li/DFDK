# Linux (default):  make
# FreeBSD:          make freebsd  (on FreeBSD)
# Haiku x86_64:     make haiku    (on Haiku, needs ncurses6_devel)
# DOS (DJGPP):      make dos
# UEFI x64:         make uefi     (needs gnu-efi headers and MinGW-w64)
# BIOS, from GRUB:  make multiboot
#
# hal.h describes what a platform has to provide.

CROSS_COMPILE	=
CC		=   $(CROSS_COMPILE)gcc
CFLAGS		=   -O2 -g -Wall -Wextra
LDLIBS		=   -lncurses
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

CORE		=   lfdk.c tui.c hexview.c pciids.c screen_pci.c screen_mem.c
HDRS		=   lfdk.h hal.h ../lfdd/lfdd.h x86/x86.h posix/posix.h haiku/poke.h linux/direct.h

LINUX_SRC	=   posix/curses.c linux/hal.c linux/direct.c
FREEBSD_SRC	=   posix/curses.c freebsd/hal.c x86/io.c x86/cmos.c
HAIKU_SRC	=   posix/curses.c haiku/hal.c x86/io.c x86/cmos.c x86/ecam.c
BARE_SRC	=   x86/x86.c x86/ecam.c x86/io.c x86/cmos.c
MB_SRC		=   multiboot/start.S multiboot/main.c multiboot/serial.c x86/x86.c x86/ecam.c x86/cmos.c

all: lfdk
freebsd: lfdk-freebsd
haiku: lfdk-haiku
dos: lfdk.exe
uefi: lfdk.efi
multiboot: lfdk.elf

lfdk: $(CORE) $(LINUX_SRC) $(HDRS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(CORE) $(LINUX_SRC) $(LDLIBS)

lfdk-freebsd: $(CORE) $(FREEBSD_SRC) $(HDRS)
	$(BSD_CC) $(CFLAGS) $(LDFLAGS) -o $@ $(CORE) $(FREEBSD_SRC) $(LDLIBS)

lfdk-haiku: $(CORE) $(HAIKU_SRC) $(HDRS)
	$(CC) $(CFLAGS) -I$(HAIKU_INC) $(LDFLAGS) -o $@ $(CORE) $(HAIKU_SRC) $(LDLIBS)

lfdk.exe: $(CORE) $(BARE_SRC) dos/main.c $(HDRS)
	$(DOS_CC) $(DOS_CFLAGS) -s -o $@ $(CORE) $(BARE_SRC) dos/main.c

lfdk.efi: $(CORE) $(BARE_SRC) uefi/main.c $(HDRS)
	$(EFI_CC) $(EFI_CFLAGS) $(EFI_LDFLAGS) -s -o $@ $(CORE) $(BARE_SRC) uefi/main.c

lfdk.elf: $(CORE) $(MB_SRC) multiboot/link.ld multiboot/serial.h $(HDRS)
	$(CC) $(MB_CFLAGS) $(MB_LDFLAGS) -s -o $@ $(CORE) $(MB_SRC)

clean:
	rm -f *.o lfdk lfdk-freebsd lfdk-haiku lfdk.exe lfdk.efi lfdk.elf

.PHONY: all freebsd haiku dos uefi multiboot clean
