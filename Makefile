

# Builds the Linux driver and the Linux program, and puts both into bin.
# For other platforms see dfdk/Makefile.
# 編譯 Linux 驅動程式與 Linux 版程式，並一起放到 bin 目錄。
# 其他平台請見 dfdk/Makefile。

all:
	mkdir -p bin
	$(MAKE) -C dfdd
	$(MAKE) -C dfdk
	cp -f dfdd/dfdd_drv.ko bin
	cp -f dfdk/dfdk bin

.PHONY: all clean

clean:
	$(MAKE) -C dfdd clean
	$(MAKE) -C dfdk clean
	rm -rf bin


