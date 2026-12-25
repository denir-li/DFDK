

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


