// SPDX-License-Identifier: GPL-2.0
/* Pressure input for the piano touch HAL. */

#include <linux/fs.h>
#include <linux/kfifo.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/poll.h>
#include <linux/uaccess.h>

#include "hid-xiaomi-pen.h"

#define PEN_PRESSURE_ID	5

struct pen_pressure {
	u8 data[15];
};

/* The panel consumes one pressure stream. Never interleave two pens. */
static DEFINE_KFIFO(reports, struct pen_pressure, 64);
static DEFINE_SPINLOCK(pen_lock);
static DECLARE_WAIT_QUEUE_HEAD(pen_wait);
static struct hid_device *source;
static bool reading;

static int pen_open(struct inode *inode, struct file *file)
{
	unsigned long flags;

	if (file->f_mode & FMODE_WRITE)
		return -EACCES;

	spin_lock_irqsave(&pen_lock, flags);
	if (reading) {
		spin_unlock_irqrestore(&pen_lock, flags);
		return -EBUSY;
	}
	reading = true;
	spin_unlock_irqrestore(&pen_lock, flags);

	return stream_open(inode, file);
}

static int pen_release(struct inode *inode, struct file *file)
{
	unsigned long flags;

	spin_lock_irqsave(&pen_lock, flags);
	reading = false;
	source = NULL;
	kfifo_reset(&reports);
	spin_unlock_irqrestore(&pen_lock, flags);
	return 0;
}

static bool pen_ready(void)
{
	unsigned long flags;
	bool ready;

	spin_lock_irqsave(&pen_lock, flags);
	ready = !kfifo_is_empty(&reports);
	spin_unlock_irqrestore(&pen_lock, flags);
	return ready;
}

static __poll_t pen_poll(struct file *file, poll_table *wait)
{
	poll_wait(file, &pen_wait, wait);
	return pen_ready() ? EPOLLIN | EPOLLRDNORM : 0;
}

static ssize_t pen_read(struct file *file, char __user *buf, size_t count,
			loff_t *pos)
{
	struct pen_pressure report;
	unsigned long flags;
	bool have_report;
	int ret;

	if (!count)
		return 0;
	if (count < sizeof(report))
		return -EMSGSIZE;

	for (;;) {
		spin_lock_irqsave(&pen_lock, flags);
		have_report = kfifo_get(&reports, &report);
		spin_unlock_irqrestore(&pen_lock, flags);
		if (have_report)
			break;
		if (file->f_flags & O_NONBLOCK)
			return -EAGAIN;
		ret = wait_event_interruptible(pen_wait, pen_ready());
		if (ret)
			return ret;
	}

	if (copy_to_user(buf, report.data, sizeof(report)))
		return -EFAULT;
	return sizeof(report);
}

static const struct file_operations pen_fops = {
	.owner = THIS_MODULE,
	.open = pen_open,
	.release = pen_release,
	.read = pen_read,
	.poll = pen_poll,
};

static struct miscdevice pen_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "piano_pen",
	.fops = &pen_fops,
	.mode = 0400,
};

static int pen_raw_event(struct hid_device *hdev, struct hid_report *report,
			 u8 *data, int size)
{
	struct pen_pressure sample;
	unsigned long flags;
	bool queued = false;

	if (report->type != HID_INPUT_REPORT || report->id != PEN_PRESSURE_ID ||
	    size != sizeof(sample) || data[0] != PEN_PRESSURE_ID)
		return 0;

	memcpy(sample.data, data, sizeof(sample));
	spin_lock_irqsave(&pen_lock, flags);
	if (reading && (!source || source == hdev)) {
		source = hdev;
		/* Prefer the newest pressure including the final tip release. */
		if (kfifo_is_full(&reports))
			kfifo_skip(&reports);
		queued = kfifo_put(&reports, sample);
	}
	spin_unlock_irqrestore(&pen_lock, flags);
	if (queued)
		wake_up_interruptible(&pen_wait);
	return 0;
}

static int pen_probe(struct hid_device *hdev, const struct hid_device_id *id)
{
	int ret;

	/* A dynamic HID driver ID must not expand the pressure ABI. */
	if (hdev->bus != BUS_BLUETOOTH || hdev->vendor != BT_VENDOR_ID_XIAOMI_PEN ||
	    (hdev->product != BT_DEVICE_ID_XIAOMI_FOCUS_PEN_PRO &&
	     hdev->product != BT_DEVICE_ID_XIAOMI_FOCUS_PEN_PRO_POCO))
		return -ENODEV;

	ret = hid_parse(hdev);
	if (ret)
		return ret;
	ret = hid_hw_start(hdev, HID_CONNECT_DEFAULT);
	if (ret)
		return ret;

	/* Keep reports flowing without opening a hidraw node in userspace. */
	ret = hid_hw_open(hdev);
	if (ret)
		hid_hw_stop(hdev);
	return ret;
}

static void pen_remove(struct hid_device *hdev)
{
	unsigned long flags;

	spin_lock_irqsave(&pen_lock, flags);
	if (source == hdev) {
		source = NULL;
		kfifo_reset(&reports);
	}
	spin_unlock_irqrestore(&pen_lock, flags);

	hid_hw_close(hdev);
	hid_hw_stop(hdev);
}

static const struct hid_device_id pen_devices[] = {
	{ HID_BLUETOOTH_DEVICE(BT_VENDOR_ID_XIAOMI_PEN,
			       BT_DEVICE_ID_XIAOMI_FOCUS_PEN_PRO) },
	{ HID_BLUETOOTH_DEVICE(BT_VENDOR_ID_XIAOMI_PEN,
			       BT_DEVICE_ID_XIAOMI_FOCUS_PEN_PRO_POCO) },
	{ }
};
MODULE_DEVICE_TABLE(hid, pen_devices);

static struct hid_driver pen_driver = {
	.name = "piano-pen",
	.id_table = pen_devices,
	.probe = pen_probe,
	.remove = pen_remove,
	.input_mapping = xiaomi_input_mapping,
	.raw_event = pen_raw_event,
};

static int __init pen_init(void)
{
	int ret;

	ret = hid_register_driver(&pen_driver);
	if (ret)
		return ret;
	ret = misc_register(&pen_misc);
	if (ret)
		hid_unregister_driver(&pen_driver);
	return ret;
}

static void __exit pen_exit(void)
{
	misc_deregister(&pen_misc);
	hid_unregister_driver(&pen_driver);
}

module_init(pen_init);
module_exit(pen_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Xiaomi Pad 8 Pro Bluetooth pen pressure bridge");
