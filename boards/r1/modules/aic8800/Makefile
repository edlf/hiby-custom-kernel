# AIC8800D80 ("AIC8800D40" on the box) Wi-Fi/Bluetooth combo of the R1 boards
# with an X1600EN/X1600HN SoC: an open drop-in for HiBy's aic8800_bsp.ko,
# aic8800_fdrv.ko and aic8800_btlpm.ko (stock RELEASE_DATE 2026_0509).
#
# Based on AICSemi's SDIO driver as published in radxa-pkg/aic8800
# (RELEASE_DATE 2026_0123), with an Ingenic X1600 platform layer that has the
# stock modules' parameters, exports and sysfs nodes, so module_driver/
# aic8800_bsp.r1 and aic8800_fdrv.load work unchanged. See README.
#
# Out-of-tree build against the configured kernel tree:
#   make -C <kernel tree> M=$PWD ARCH=mips CROSS_COMPILE=mips-linux-gnu- modules
obj-m += aic8800_bsp/
obj-m += aic8800_btlpm/
ifneq ($(CONFIG_CFG80211),)
obj-m += aic8800_fdrv/
endif

# The symbols of the HiBy modules aic8800_bsp calls (soc_msc, soc_utils,
# utils), so that modpost records them in "depends" as the vendor module does.
KBUILD_EXTRA_SYMBOLS := $(KBUILD_EXTMOD)/hiby.symvers
