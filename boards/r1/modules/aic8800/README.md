# aic8800: the R1's AIC8800D80 Wi-Fi/Bluetooth

Open replacements for HiBy's `aic8800_bsp.ko`, `aic8800_fdrv.ko` and
`aic8800_btlpm.ko`: the radio of the R1 boards with an X1600EN/X1600HN SoC
(`r1_wireless_select.sh` picks them over the BCM path by the SoC id).

## Source

AICSemi's SDIO driver as published in
[radxa-pkg/aic8800](https://github.com/radxa-pkg/aic8800), `src/SDIO/driver_fw/driver/aic8800`
(RELEASE_DATE `2026_0123_5f7be68d`). The stock modules are AICSemi's
`2026_0509_2195ae36` with HiBy's changes. Left out of the copy: the firmware
array (`CONFIG_FIRMWARE_ARRAY` is off) and the Bluetooth LPM files nothing
builds. The vendor Makefiles are replaced by kbuild ones that keep the
options the stock build has.

## What matches the stock modules

Checked against `extracted_assets/r1/rootfs/module_driver/` with `nm` and
`modinfo`:

- the same module parameters, so `aic8800_bsp.r1` and `aic8800_fdrv.load`
  load these unchanged (`gpio_wlan_wake_host` and `aic8800d40_rx_phase_val`,
  which the script passes, are in neither: the kernel ignores them);
- the same exported symbols (`aicbsp_*`, `aic_wlan_init/deinit/power_on/power_off`,
  `get_sdio_func`, `set_irq_handler`, `dpd_res`, ...);
- the same SDIO aliases, "depends" and vermagic;
- no import the stock modules do not have;
- the same parameter defaults (debug levels, thread priorities, `fw_poll_us=500`);
- the same sysfs and rfkill: platform device `aic-bsp` with
  `aicbsp_info/{cpmode,hwinfo,fwdebug}`, platform device `aic-bt` with the
  rfkill `bluetooth`;
- firmware from `/lib/firmware/aic8800d40_sdio_fw` (`aic_fw_path` overrides it).

## The Ingenic part (`aic8800_bsp/aic_ingenic.c`)

Taken from the stock module's code: `wlan_mmc_num`, `gpio_wlan_reg_on`,
`gpio_wlan_power_on`/`wifi_power_valid_level` and `early_power_off`, the
`aic_wlan_*` power sequence (32 kHz LPO from `soc_utils`, REG_ON, then
`jzmmc_manual_detect()` of `soc_msc`), the wake lock and the reboot notifier
that drops REG_ON. It differs in one point: on power off the card is first
taken out of the MMC core (`jzmmc_manual_detect(n, 0)`), so the next power on
enumerates it afresh.

HiBy's other additions, redone here:

- `fw_poll_us`: while the firmware is downloaded, a command waits for its
  confirmation by running the SDIO interrupt handler every `fw_poll_us`
  (100 to 5000, 0 waits for the interrupt), with the `[AIC_FW]` timing lines;
- the `[AIC_POWER]` lines of who holds the chip powered;
- `aicbsp_sdio_init()` unregisters its SDIO driver when the probe times out;
- `aic8800_fdrv`: `disable_5g` (drops 5 GHz after the firmware reports it),
  `busirq_thread_prio`, and `ic_temp`, which is accepted and not used.

## Not checked

These have been built, not run on a player. To try them, copy the three .ko
from `output/r1/modules/` over the ones in `module_driver/` on an R1 with
the AIC chip.
