// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2026, DuhanROM. All rights reserved.
 * Dynamic AIDL / New (0-255) and Legacy (0-25500) brightness method
 */

#include <linux/compiler.h>
#include <linux/export.h>
#include <linux/types.h>
#include <linux/moduleparam.h>
#include <linux/kernel.h>
#include <linux/init.h>

#include <linux/duhanrom/brightness.h>

/*
 * aidl_brightness:
 *   1 = AIDL / NEW   (Default: OneUI 7, OneUI 8 and above, AIDL Lights HAL: 0..255)
 *   0 = LEGACY / OLD (OneUI 6 and below, AOSP legacy scale: 0..25500)
 */
static int aidl_brightness = 1;
module_param_named(aidl_brightness, aidl_brightness, int, 0644);

/* cmdline support: 'aidl_brightness=1' or 'aidl_brightness=0' */
static int __init parse_aidl_brightness_cmdline(char *str)
{
	get_option(&str, &aidl_brightness);
	pr_info("DuhanROM: aidl_brightness cmdline set to %d\n", aidl_brightness);
	return 0;
}
early_param("aidl_brightness", parse_aidl_brightness_cmdline);

/* alias: 'new_brightness=1' or 'new_brightness=0' */
static int __init parse_new_brightness_cmdline(char *str)
{
	return parse_aidl_brightness_cmdline(str);
}
early_param("new_brightness", parse_new_brightness_cmdline);

/*
 * UN1CA_BRIGHTNESS_PANEL_MAX: the AIDL HAL sends 0..(panel max / 100); with
 * extra brightness on One UI 8 that is up to 448 on the S9+ (max 44800).
 * A fixed 420 cut-off passed 421..448 through unscaled (447/44800 = black).
 * Scale every value that fits the panel after scaling; larger values are
 * already raw (e.g. the 12800 boot animation level).
 *
 * Auto brightness in direct sunlight asks for HBM levels just above the UI
 * maximum (e.g. 449..600 on the S9+). Passed through unscaled those are
 * ~1% of the panel range, so the screen went almost black outdoors. Treat
 * anything up to twice the UI maximum as a UI value and clamp it to the
 * panel maximum; only values beyond that are raw panel levels.
 */
int get_fixed_brightness_max(int brightness, int max_brightness)
{
	if (aidl_brightness == 1) {
		int ui_max = max_brightness / 100;

		if (ui_max < 420)
			ui_max = 420;

		if (brightness > 0 && brightness <= ui_max)
			return brightness * 100;

		if (brightness > ui_max && brightness < ui_max * 2)
			return max_brightness > 0 ? max_brightness : ui_max * 100;
	}

	return brightness;
}
EXPORT_SYMBOL_GPL(get_fixed_brightness_max);

int get_fixed_brightness(int brightness)
{
	return get_fixed_brightness_max(brightness, 0);
}
EXPORT_SYMBOL_GPL(get_fixed_brightness);
