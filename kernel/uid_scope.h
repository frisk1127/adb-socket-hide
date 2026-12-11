/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADBHIDE_UID_SCOPE_H
#define ADBHIDE_UID_SCOPE_H
#include <linux/types.h>
bool adb_scope_contains(uid_t uid);
unsigned int adb_scope_count(void);
u64 adb_scope_generation(void);
unsigned int adb_pkg_count(void);
bool adb_pkg_matches_path(const char *path);
bool adb_iso_lookup(pid_t tgid, uid_t uid, bool *allow_props);
void adb_iso_add(pid_t tgid, uid_t uid, bool allow_props);
void adb_iso_purge_uid(uid_t uid);
void adb_iso_clear_all(void);
unsigned int adb_iso_active_count(void);
#endif
