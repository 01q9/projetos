/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _ION_MSM_COMPAT_H
#define _ION_MSM_COMPAT_H
#include <linux/fs.h>
int ion_msm_compat_open(struct inode *inode, struct file *filp);
int ion_msm_compat_release(struct inode *inode, struct file *filp);
long ion_msm_compat_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);
long ion_msm_compat_compat_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);
bool ion_msm_compat_is_legacy_cmd(unsigned int cmd);
#endif
