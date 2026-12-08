/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADBHIDE_UID_SCOPE_H
#define ADBHIDE_UID_SCOPE_H
#include <linux/types.h>
bool adb_scope_contains(uid_t uid);
unsigned int adb_scope_count(void);
u64 adb_scope_generation(void);
#endif
