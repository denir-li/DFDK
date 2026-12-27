# The Linux kernel module dfdd_drv.ko, for the running kernel. For another one:
#   make KERNELDIR=/lib/modules/VERSION/build
# Linux 核心模組 dfdd_drv.ko，預設供執行中的核心使用。若要供其他核心使用：
#   make KERNELDIR=/lib/modules/版本/build

CONFIG_DFDD=m

obj-$(CONFIG_DFDD) := dfdd_drv.o
dfdd_drv-objs := libpci_x86.o libmem.o libio.o libi2c_ich.o dfdd.o
# make DFDD_DEBUG=1 for debug messages
# make DFDD_DEBUG=1 可啟用除錯訊息
ccflags-$(if $(DFDD_DEBUG),y) += -DDFDD_DEBUG

KERNELDIR ?= /lib/modules/$(shell uname -r)/build

PWD := $(shell pwd)

default:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules

clean:
	rm -rf *.o *.ko *.mod.c .*.cmd .*.o.d .tmp_versions Module.symvers modules.order Module.markers

