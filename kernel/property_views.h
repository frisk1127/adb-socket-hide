/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADBHIDE_PROPERTY_VIEWS_H
#define ADBHIDE_PROPERTY_VIEWS_H
#include <linux/atomic.h>
extern atomic64_t property_views, property_failures, property_remaps, remap_failures;
void adbhide_property_fd(unsigned int fd);
void adbhide_remap_inherited(void);
#endif
