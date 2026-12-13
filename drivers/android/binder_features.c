/*
 * Minimal "binder" filesystem: only /features.
 *
 * Android's init mounts "binder" on /dev/binderfs and libbinder reads
 * /dev/binderfs/features/<name> to find out what the driver supports.  This
 * driver still creates its device nodes as misc devices, so only the feature
 * files are provided; init keeps using /dev/binder and friends.
 *
 * Copyright (C) 2026 Eend15
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/pagemap.h>
#include <linux/seq_file.h>

#define BINDER_FEATURES_MAGIC	0x6c6f6f70	/* same as binderfs */

static const char * const binder_features[] = {
	"freeze_notification",
	"oneway_spam_detection",
};

static int binder_features_show(struct seq_file *m, void *unused)
{
	seq_puts(m, "1\n");
	return 0;
}

static int binder_features_open(struct inode *inode, struct file *file)
{
	return single_open(file, binder_features_show, NULL);
}

static const struct file_operations binder_features_fops = {
	.owner		= THIS_MODULE,
	.open		= binder_features_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= single_release,
};

static const struct super_operations binder_features_super_ops = {
	.statfs		= simple_statfs,
	.drop_inode	= generic_delete_inode,
};

static struct inode *binder_features_inode(struct super_block *sb, umode_t mode)
{
	struct inode *inode = new_inode(sb);

	if (!inode)
		return NULL;
	inode->i_ino = get_next_ino();
	inode->i_mode = mode;
	inode->i_atime = inode->i_mtime = inode->i_ctime = current_time(inode);
	if (S_ISDIR(mode)) {
		inode->i_op = &simple_dir_inode_operations;
		inode->i_fop = &simple_dir_operations;
		set_nlink(inode, 2);
	} else {
		inode->i_fop = &binder_features_fops;
	}
	return inode;
}

static struct dentry *binder_features_add(struct dentry *parent,
					  const char *name, umode_t mode)
{
	struct dentry *dentry = d_alloc_name(parent, name);
	struct inode *inode;

	if (!dentry)
		return NULL;
	inode = binder_features_inode(parent->d_sb, mode);
	if (!inode) {
		dput(dentry);
		return NULL;
	}
	if (S_ISDIR(mode))
		inc_nlink(d_inode(parent));
	d_add(dentry, inode);
	return dentry;
}

static int binder_features_fill_super(struct super_block *sb, void *data,
				      int silent)
{
	struct inode *root;
	struct dentry *dir;
	int i;

	/* init passes "stats=global"; there are no binder_logs here to tune */
	sb->s_blocksize = PAGE_SIZE;
	sb->s_blocksize_bits = PAGE_SHIFT;
	sb->s_maxbytes = MAX_LFS_FILESIZE;
	sb->s_magic = BINDER_FEATURES_MAGIC;
	sb->s_op = &binder_features_super_ops;
	sb->s_time_gran = 1;

	root = binder_features_inode(sb, S_IFDIR | 0755);
	if (!root)
		return -ENOMEM;
	sb->s_root = d_make_root(root);
	if (!sb->s_root)
		return -ENOMEM;

	dir = binder_features_add(sb->s_root, "features", S_IFDIR | 0755);
	if (!dir)
		return -ENOMEM;
	for (i = 0; i < ARRAY_SIZE(binder_features); i++) {
		if (!binder_features_add(dir, binder_features[i],
					 S_IFREG | 0444))
			return -ENOMEM;
	}
	return 0;
}

static struct dentry *binder_features_mount(struct file_system_type *fs_type,
					    int flags, const char *dev_name,
					    void *data)
{
	return mount_nodev(fs_type, flags, data, binder_features_fill_super);
}

static struct file_system_type binder_features_fs_type = {
	.name		= "binder",
	.mount		= binder_features_mount,
	.kill_sb	= kill_litter_super,
};

static int __init binder_features_init(void)
{
	return register_filesystem(&binder_features_fs_type);
}
device_initcall(binder_features_init);
