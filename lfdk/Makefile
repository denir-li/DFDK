# Linux (default):  make
# DOS (DJGPP):      make dos
# UEFI x64:         make uefi     (needs gnu-efi headers and MinGW-w64)
#
# hal.h describes what a platform has to provide.

CROSS_COMPILE	=
CC		=   $(CROSS_COMPILE)gcc
CFLAGS		=   -O2 -g -Wall -Wextra
LDLIBS		=   -lncurses

DOS_CC		=   i586-pc-msdosdjgpp-gcc
DOS_CFLAGS	=   -O2 -Wall -Wextra

EFI_CC		=   x86_64-w64-mingw32-gcc
EFI_INC		=   /usr/include/efi
EFI_CFLAGS	=   -O2 -Wall -Wextra -ffreestanding -fshort-wchar -fno-stack-protector \
			-mno-red-zone -mno-stack-arg-probe \
			-I$(EFI_INC) -I$(EFI_INC)/x86_64
EFI_LDFLAGS	=   -nostdlib -shared -Wl,-Bsymbolic -Wl,--subsystem,10 -Wl,-e,efi_main

CORE		=   lfdk.c tui.c hexview.c pciids.c screen_pci.c screen_mem.c
HDRS		=   lfdk.h hal.h ../lfdd/lfdd.h x86/x86.h

all: lfdk
dos: lfdk.exe
uefi: lfdk.efi

lfdk: $(CORE) linux/main.c $(HDRS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(CORE) linux/main.c $(LDLIBS)

lfdk.exe: $(CORE) x86/x86.c dos/main.c $(HDRS)
	$(DOS_CC) $(DOS_CFLAGS) -s -o $@ $(CORE) x86/x86.c dos/main.c

lfdk.efi: $(CORE) x86/x86.c uefi/main.c $(HDRS)
	$(EFI_CC) $(EFI_CFLAGS) $(EFI_LDFLAGS) -s -o $@ $(CORE) x86/x86.c uefi/main.c

clean:
	rm -f *.o lfdk lfdk.exe lfdk.efi

.PHONY: all dos uefi clean
