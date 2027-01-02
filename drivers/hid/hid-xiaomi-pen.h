/* SPDX-License-Identifier: GPL-2.0 */
#ifndef HID_XIAOMI_PEN_H
#define HID_XIAOMI_PEN_H

#include <linux/hid.h>
#include "hid-ids.h"

/*
 * The Focus Pen and Focus Pen Pro send their gestures, tip pressure and
 * motion in reports 2, 5 and 6 for the touch controller host.
 * The descriptor leaves the pressure and motion collections
 * on the keyboard usage page, so the input layer would turn every sample into
 * a Keypad Plus press and every gesture into keypad navigation. Keep them off
 * the input devices.
 */
static int xiaomi_input_mapping(struct hid_device *hdev, struct hid_input *hi,
				struct hid_field *field, struct hid_usage *usage,
				unsigned long **bit, int *max)
{
	if (hdev->vendor != BT_VENDOR_ID_XIAOMI_PEN)
		return 0;

	/*
	 * Stock reads the squeeze, double tap and slide gestures as buttons
	 * 7 to 10 of the HID button page. Only the keyboard page is noise.
	 */
	if ((usage->hid & HID_USAGE_PAGE) == HID_UP_BUTTON)
		return 0;

	switch (field->report->id) {
	case 2:
		/*
		 * Without its report 2 keys a pen may get no input device, and
		 * the panel only scans for pens that have one. Only the Pro has
		 * always had them dropped.
		 */
		if (hdev->product != BT_DEVICE_ID_XIAOMI_FOCUS_PEN_PRO)
			return 0;
		return -1;
	case 5:
	case 6:
		return -1;
	}

	return 0;
}

#endif
