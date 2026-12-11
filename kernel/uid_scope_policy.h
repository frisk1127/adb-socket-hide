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
#define ADB_PKG_MAX 64
#define ADB_PKG_NAME_MAX 128
#define ADB_PKG_TEXT_MAX 2048
#define ADB_ISO_APPID_MIN 90000U
#define ADB_ISO_APPID_MAX 99999U

struct adb_uid_set { unsigned int count; unsigned int uids[ADB_SCOPE_MAX]; };
struct adb_pkg_set { unsigned int count; char pkgs[ADB_PKG_MAX][ADB_PKG_NAME_MAX]; };

static inline int scope_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static inline int adb_uid_is_isolated(unsigned int uid)
{
	unsigned int appid = uid % 100000U;
	return appid >= ADB_ISO_APPID_MIN && appid <= ADB_ISO_APPID_MAX;
}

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

static inline int adb_pkg_char(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	       (c >= '0' && c <= '9') || c == '_' || c == '.';
}

static inline int adb_parse_pkgs(const char *text, struct adb_pkg_set *out)
{
	const char *p = text;
	unsigned int i;
	memset(out, 0, sizeof(*out));
	if (!p || strlen(p) > ADB_PKG_TEXT_MAX) return -E2BIG;
	while (scope_space(*p)) p++;
	if (!*p) return 0;
	for (;;) {
		const char *start = p;
		size_t len = 0;
		int dots = 0, prev_dot = 1;
		while (*p && *p != ',' && !scope_space(*p)) {
			if (!adb_pkg_char(*p)) return -EINVAL;
			if (*p == '.') {
				if (prev_dot) return -EINVAL;
				dots++;
				prev_dot = 1;
			} else {
				prev_dot = 0;
			}
			len++;
			if (len >= ADB_PKG_NAME_MAX) return -E2BIG;
			p++;
		}
		if (!len || !dots || prev_dot) return -EINVAL;
		for (i = 0; i < out->count; i++) {
			if (strlen(out->pkgs[i]) == len && !memcmp(out->pkgs[i], start, len)) break;
		}
		if (i == out->count) {
			if (out->count == ADB_PKG_MAX) return -E2BIG;
			memcpy(out->pkgs[out->count], start, len);
			out->pkgs[out->count][len] = '\0';
			out->count++;
		}
		while (scope_space(*p)) p++;
		if (!*p) return 0;
		if (*p++ != ',') return -EINVAL;
		while (scope_space(*p)) p++;
	}
}

static inline int adb_ends_with(const char *str, size_t len, const char *suffix, size_t slen)
{
	return len > slen && !memcmp(str + len - slen, suffix, slen);
}

static inline int adb_dname_is_app_artifact(const char *name)
{
	size_t len;
	if (!name) return 0;
	len = strlen(name);
	return adb_ends_with(name, len, ".apk", 4) ||
	       adb_ends_with(name, len, ".odex", 5) ||
	       adb_ends_with(name, len, ".vdex", 5) ||
	       adb_ends_with(name, len, ".so", 3);
}

/* Match Android /data/app/<pkg>-.../... or /data/app/~~.../<pkg>-.../... */
static inline int adb_path_matches_pkgs(const char *path, const struct adb_pkg_set *set)
{
	const char *p, *dash, *slash;
	size_t seg_len;
	unsigned int i;
	if (!path || !set || !set->count) return 0;
	if (memcmp(path, "/data/app/", 10)) return 0;
	p = path + 10;
	if (p[0] == '~' && p[1] == '~') {
		slash = strchr(p, '/');
		if (!slash || !slash[1]) return 0;
		p = slash + 1;
	}
	slash = strchr(p, '/');
	if (!slash) return 0;
	dash = memchr(p, '-', (size_t)(slash - p));
	if (!dash || dash == p) return 0;
	seg_len = (size_t)(dash - p);
	for (i = 0; i < set->count; i++) {
		if (strlen(set->pkgs[i]) == seg_len && !memcmp(p, set->pkgs[i], seg_len))
			return 1;
	}
	return 0;
}
#endif
