// SPDX-License-Identifier: GPL-2.0
//
// The Ingenic X1600 board side of aic8800_bsp, as HiBy's R1 module has it:
// the same parameters, the same exported aic_wlan_* calls and the same power
// sequence, so that module_driver/aic8800_bsp.r1 loads this module unchanged:
//
//   insmod aic8800_bsp.ko wlan_mmc_num=0 gpio_wlan_power_on=-1
//          wifi_power_valid_level=0 gpio_wlan_reg_on=PB03 early_power_off=1
//          fw_poll_us=500 ...
//
//   wlan_mmc_num            the MSC controller the chip is on; soc_msc.ko has
//                           it as a manual card-detect host
//   gpio_wlan_reg_on        WL_REG_ON/CHIP_EN, by pin name ("PB03")
//   gpio_wlan_power_on      an optional supply switch (-1: none), active at
//                           wifi_power_valid_level
//   early_power_off         1: claim REG_ON and hold it low at load, so the
//                           chip stays off until Wi-Fi or Bluetooth is wanted
//
// The stock script also passes gpio_wlan_wake_host and aic8800d40_rx_phase_val,
// which the stock module does not have either: the kernel ignores them.
//
// The SDIO card is not polled by soc_msc: jzmmc_manual_detect() tells it the
// card is there, after REG_ON is raised. The 32 kHz LPO on PC26 comes from
// soc_utils.ko.

#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/device.h>
#include <linux/reboot.h>

#include "aic_ingenic.h"

// utils.ko
extern const struct kernel_param_ops param_gpio_ops;
extern char *gpio_to_str(int gpio, char *buf);
// soc_msc.ko
extern int jzmmc_manual_detect(int index, int on);
extern int jzmmc_clk_ctrl(int index, int on);
// soc_utils.ko
extern void ingenic_rtc32k_enable(void);
extern void ingenic_rtc32k_disable(void);

static int wlan_mmc_num = -1;
module_param(wlan_mmc_num, int, 0644);

static int wifi_power_valid_level = -1;
module_param(wifi_power_valid_level, int, 0644);

static int wlan_reg_on = -1;
module_param_cb(gpio_wlan_reg_on, &param_gpio_ops, &wlan_reg_on, 0644);

static int wlan_power_on = -1;
module_param_cb(gpio_wlan_power_on, &param_gpio_ops, &wlan_power_on, 0644);

static int aicbsp_early_power_off;
module_param_named(early_power_off, aicbsp_early_power_off, int, 0644);

static struct wakeup_source wifi_wake_lock;
static int rtc32k_on;
// 0: not set up yet, 1: pins claimed, -1: setting up failed
static int wlan_state;

int aic_wlan_init(void)
{
	char pin[16];
	int ret;

	wlan_state = -1;

	if (wlan_mmc_num < 0) {
		pr_err("wlan_mmc_num must be define!\n");
		return -EINVAL;
	}
	if (wlan_reg_on < 0) {
		pr_err("wlan_reg_on must be define!\n");
		return -EINVAL;
	}

	ret = gpio_request_one(wlan_reg_on, GPIOF_OUT_INIT_LOW, "wlan_reg_on");
	if (ret < 0) {
		pr_err("gpio_wlan_reg_on:%s request failed!\n", gpio_to_str(wlan_reg_on, pin));
		return -EINVAL;
	}
	msleep(100);

	if (wlan_power_on != -1) {
		// requested in its inactive state
		ret = gpio_request_one(wlan_power_on,
				       wifi_power_valid_level ? GPIOF_OUT_INIT_LOW : GPIOF_OUT_INIT_HIGH,
				       "wlan_power_on");
		if (ret < 0) {
			pr_err("wlan_power_on:%s request failed!\n", gpio_to_str(wlan_power_on, pin));
			gpio_free(wlan_reg_on);
			return -EINVAL;
		}
	}

	wakeup_source_prepare(&wifi_wake_lock, "wifi_wake_lock");
	wakeup_source_add(&wifi_wake_lock);
	wlan_state = 1;
	return 0;
}
EXPORT_SYMBOL(aic_wlan_init);

int aic_wlan_deinit(void)
{
	if (wlan_state != 1)
		return 0;

	gpio_set_value(wlan_reg_on, 0);
	gpio_free(wlan_reg_on);
	if (wlan_power_on != -1)
		gpio_free(wlan_power_on);
	jzmmc_clk_ctrl(wlan_mmc_num, 0);
	wakeup_source_remove(&wifi_wake_lock);
	wakeup_source_drop(&wifi_wake_lock);
	wlan_state = 0;
	return 0;
}
EXPORT_SYMBOL(aic_wlan_deinit);

// flag RESET pulses REG_ON with the bus clock running; NORMAL powers the chip
// up and has the MMC core enumerate it.
int aic_wlan_power_on(int flag)
{
	if (wlan_state < 0)
		return -EINVAL;
	if (wlan_state == 0 && aic_wlan_init())
		return -ENODEV;

	pr_err("wlan power on: %s\n", flag ? "init" : "poweron");

	if (!rtc32k_on) {
		ingenic_rtc32k_enable();
		rtc32k_on = 1;
	}

	switch (flag) {
	case AIC_WLAN_RESET:
		pr_info("aic_wlan_power_on, RESET");
		jzmmc_clk_ctrl(wlan_mmc_num, 1);
		gpio_set_value(wlan_reg_on, 0);
		msleep(100);
		gpio_set_value(wlan_reg_on, 1);
		msleep(100);
		break;
	case AIC_WLAN_NORMAL:
		pr_info("aic_wlan_power_on  NORMAL\n");
		gpio_set_value(wlan_reg_on, !wifi_power_valid_level);
		msleep(100);
		if (wlan_power_on != -1)
			gpio_set_value(wlan_power_on, wifi_power_valid_level);
		gpio_set_value(wlan_reg_on, 1);
		msleep(100);
		jzmmc_manual_detect(wlan_mmc_num, 1);
		break;
	}

	__pm_stay_awake(&wifi_wake_lock);
	return 0;
}
EXPORT_SYMBOL(aic_wlan_power_on);

int aic_wlan_power_off(int flag)
{
	if (wlan_state != 1)
		return 0;

	pr_err("wlan power off: %s\n", flag ? "initok" : "poweroff");

	if (flag == AIC_WLAN_RESET || flag == AIC_WLAN_NORMAL)
		gpio_set_value(wlan_reg_on, 0);

	if (rtc32k_on) {
		ingenic_rtc32k_disable();
		rtc32k_on = 0;
	}

	__pm_relax(&wifi_wake_lock);
	return 0;
}
EXPORT_SYMBOL(aic_wlan_power_off);

// REG_ON low on halt, power off and restart, so the chip does not stay up
// across a warm reboot.
static int aicbsp_reboot_notify(struct notifier_block *nb, unsigned long code, void *unused)
{
	if (code == SYS_RESTART || code == SYS_HALT || code == SYS_POWER_OFF)
		aic_wlan_power_off(AIC_WLAN_NORMAL);
	return NOTIFY_DONE;
}

static struct notifier_block aicbsp_reboot_notifier = {
	.notifier_call = aicbsp_reboot_notify,
};
static int aicbsp_reboot_notifier_registered;

void aic_ingenic_init(void)
{
	int ret;

	if (aicbsp_early_power_off) {
		ret = aic_wlan_init();
		if (ret)
			pr_err("aicbsp: early wlan power off failed: %d\n", ret);
		else
			pr_info("aicbsp: early_power_off=1, REG_ON held low\n");
	}

	ret = register_reboot_notifier(&aicbsp_reboot_notifier);
	if (ret)
		pr_err("register reboot notifier failed: %d\n", ret);
	else
		aicbsp_reboot_notifier_registered = 1;
}

void aic_ingenic_exit(void)
{
	if (aicbsp_reboot_notifier_registered) {
		unregister_reboot_notifier(&aicbsp_reboot_notifier);
		aicbsp_reboot_notifier_registered = 0;
	}
	aic_wlan_power_off(AIC_WLAN_NORMAL);
	aic_wlan_deinit();
}

// aicbsp_platform_power_on/off of aicsdio.c
int aic_ingenic_power_on(void)
{
	return aic_wlan_power_on(AIC_WLAN_NORMAL);
}

void aic_ingenic_power_off(void)
{
	// the card is taken out of the MMC core before its power goes, so that
	// the next power on enumerates it afresh
	if (wlan_state == 1)
		jzmmc_manual_detect(wlan_mmc_num, 0);
	aic_wlan_power_off(AIC_WLAN_NORMAL);
	aic_wlan_deinit();
}
