CONFIG_DFDD=m

obj-$(CONFIG_DFDD) := dfdd_drv.o
dfdd_drv-objs := libpci_x86.o libmem.o libio.o libi2c_ich.o dfdd.o
# make DFDD_DEBUG=1 for debug messages
ccflags-$(if $(DFDD_DEBUG),y) += -DDFDD_DEBUG

KERNELDIR ?= /lib/modules/$(shell uname -r)/build

PWD := $(shell pwd)

default:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules

clean:
	rm -rf *.o *.ko *.mod.c .*.cmd .*.o.d .tmp_versions Module.symvers modules.order Module.markers

