/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2026, DuhanROM. All rights reserved.
 */

#ifndef _LINUX_DUHANROM_BRIGHTNESS_H
#define _LINUX_DUHANROM_BRIGHTNESS_H

int get_fixed_brightness(int brightness);
int get_fixed_brightness_max(int brightness, int max_brightness);

#endif /* _LINUX_DUHANROM_BRIGHTNESS_H */
