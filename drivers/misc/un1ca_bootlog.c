// SPDX-License-Identifier: GPL-2.0
#include <linux/bio.h>
#include <linux/blkdev.h>
#include <linux/fs.h>
#include <linux/gfp.h>
#include <linux/init.h>
#include <linux/kdev_t.h>
#include <linux/kernel.h>
#include <linux/kmsg_dump.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/reboot.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/workqueue.h>

/*
 * Persistent early-boot kernel logger for Exynos9810 bring-up.
 * Writes the full kernel printk ring buffer (from t=0.0s) into the unused
 * upper region of the MISC partition (sda15, offset 256 KiB, size 256 KiB).
 * BCB lives in the first 4 KiB of MISC and is never touched.
 */
#define UN1CA_MISC_DEV       MKDEV(8, 15)
#define UN1CA_LOG_OFFSET_SEC 512ULL          /* 256 KiB in 512B sectors */
#define UN1CA_LOG_PAGES      64              /* 256 KiB */
#define UN1CA_LOG_SIZE       (UN1CA_LOG_PAGES * PAGE_SIZE)

static DEFINE_MUTEX(un1ca_bootlog_lock);
static char *un1ca_log_buf;
static struct delayed_work un1ca_bootlog_work;
static int un1ca_bootlog_ticks;

static int un1ca_write_page(struct block_device *bdev, sector_t sector,
			    struct page *page)
{
	struct bio *bio;
	int ret;

	bio = bio_alloc(GFP_KERNEL, 1);
	if (!bio)
		return -ENOMEM;

	bio->bi_bdev = bdev;
	bio->bi_iter.bi_sector = sector;
	bio_set_op_attrs(bio, REQ_OP_WRITE, WRITE_SYNC);

	if (bio_add_page(bio, page, PAGE_SIZE, 0) != PAGE_SIZE) {
		bio_put(bio);
		return -EIO;
	}

	ret = submit_bio_wait(bio);
	bio_put(bio);
	return ret;
}

void un1ca_bootlog_flush_now(const char *tag)
{
	struct block_device *bdev;
	struct kmsg_dumper dumper;
	struct page *page;
	size_t hdr_len, dump_len = 0, total_len;
	int i, ret;

	if (!un1ca_log_buf || in_interrupt() || irqs_disabled())
		return;

	if (!mutex_trylock(&un1ca_bootlog_lock))
		return;

	bdev = blkdev_get_by_dev(UN1CA_MISC_DEV, FMODE_WRITE, NULL);
	if (IS_ERR(bdev)) {
		mutex_unlock(&un1ca_bootlog_lock);
		return;
	}

	page = alloc_page(GFP_KERNEL);
	if (!page) {
		blkdev_put(bdev, FMODE_WRITE);
		mutex_unlock(&un1ca_bootlog_lock);
		return;
	}

	memset(un1ca_log_buf, 0, UN1CA_LOG_SIZE);
	memset(&dumper, 0, sizeof(dumper));
	dumper.active = true;

	hdr_len = scnprintf(un1ca_log_buf, 128,
			    "=== UN1CA_EARLY_BOOTLOG tag=%s ===\n",
			    tag ? tag : "tick");
	kmsg_dump_rewind_nolock(&dumper);
	kmsg_dump_get_buffer(&dumper, true,
			     un1ca_log_buf + hdr_len,
			     UN1CA_LOG_SIZE - hdr_len - 1,
			     &dump_len);
	total_len = hdr_len + dump_len;
	if (total_len > UN1CA_LOG_SIZE)
		total_len = UN1CA_LOG_SIZE;

	for (i = 0; i < UN1CA_LOG_PAGES; i++) {
		size_t off = (size_t)i * PAGE_SIZE;

		memcpy(page_address(page), un1ca_log_buf + off, PAGE_SIZE);
		ret = un1ca_write_page(bdev,
				       UN1CA_LOG_OFFSET_SEC + (sector_t)(i * (PAGE_SIZE / 512)),
				       page);
		if (ret)
			break;
		if (off + PAGE_SIZE >= total_len + PAGE_SIZE)
			break;
	}

	__free_page(page);
	blkdev_put(bdev, FMODE_WRITE);
	mutex_unlock(&un1ca_bootlog_lock);
}
EXPORT_SYMBOL_GPL(un1ca_bootlog_flush_now);

static void un1ca_bootlog_worker(struct work_struct *work)
{
	un1ca_bootlog_flush_now("periodic");
	if (++un1ca_bootlog_ticks < 45)
		schedule_delayed_work(&un1ca_bootlog_work, msecs_to_jiffies(2000));
}

static int un1ca_bootlog_reboot(struct notifier_block *nb,
				unsigned long action, void *data)
{
	un1ca_bootlog_flush_now("reboot");
	return NOTIFY_DONE;
}

static struct notifier_block un1ca_bootlog_nb = {
	.notifier_call = un1ca_bootlog_reboot,
	.priority = INT_MAX,
};

static int __init un1ca_bootlog_init(void)
{
	un1ca_log_buf = vmalloc(UN1CA_LOG_SIZE);
	if (!un1ca_log_buf)
		return -ENOMEM;

	INIT_DELAYED_WORK(&un1ca_bootlog_work, un1ca_bootlog_worker);
	register_reboot_notifier(&un1ca_bootlog_nb);
	schedule_delayed_work(&un1ca_bootlog_work, msecs_to_jiffies(1000));
	pr_info("un1ca_bootlog: early-boot persistent logger armed (sda15 @ 256KiB)\n");
	return 0;
}
late_initcall(un1ca_bootlog_init);
