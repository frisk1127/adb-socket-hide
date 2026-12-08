/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADBHIDE_UID_SCOPE_POLICY_H
#define ADBHIDE_UID_SCOPE_POLICY_H
#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <string.h>
#endif
#define ADB_SCOPE_MAX 32
struct adb_uid_set { unsigned int count; unsigned int uids[ADB_SCOPE_MAX]; };
static inline int scope_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static inline int adb_parse_scope(const char *text, struct adb_uid_set *out)
{
	const char *p = text;
	unsigned int uid, i;
	memset(out, 0, sizeof(*out));
	if (!p || strlen(p) > 512) return -E2BIG;
	while (scope_space(*p)) p++;
	if (!*p) return 0;
	for (;;) {
		uid = 0;
		if (*p < '0' || *p > '9') return -EINVAL;
		while (*p >= '0' && *p <= '9') {
			unsigned int digit = (unsigned int)(*p++ - '0');
			if (uid > (4294967294U - digit) / 10) return -ERANGE;
			uid = uid * 10 + digit;
		}
		if (uid % 100000 < 10000) return -EINVAL;
		for (i = 0; i < out->count; i++) if (out->uids[i] == uid) break;
		if (i == out->count) {
			if (out->count == ADB_SCOPE_MAX) return -E2BIG;
			out->uids[out->count++] = uid;
		}
		while (scope_space(*p)) p++;
		if (!*p) return 0;
		if (*p++ != ',') return -EINVAL;
		while (scope_space(*p)) p++;
	}
}
#endif
