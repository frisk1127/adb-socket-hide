/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADBHIDE_POLICY_H
#define ADBHIDE_POLICY_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/string.h>
#include <linux/errno.h>
#else
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
typedef uint64_t u64;
typedef int64_t s64;
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;
#endif

#define ADBHIDE_PATH_LIMIT 512

static inline u32 adbhide_u32(const void *data)
{
	u32 value;
	memcpy(&value, data, sizeof(value));
	return value;
}

static inline int adbhide_validate_snapshot(const void *buffer, size_t size)
{
	const u8 *data = (const u8 *)buffer + 128;
	u32 stack[64] = {0}, used, visited = 0;
	size_t depth = 1;
	if (size < 128 || adbhide_u32((const u8 *)buffer + 8) != 0x504f5250 ||
	    adbhide_u32((const u8 *)buffer + 12) != 0xfc6ed0ab) return -EINVAL;
	used = adbhide_u32(buffer);
	if (used > size - 128) return -EINVAL;
	while (depth) {
		u32 at = stack[--depth], length, property, edge;
		if (++visited > 4096 || at & 3 || at > used || used - at < 21) return -EINVAL;
		length = adbhide_u32(data + at);
		if (length >= used - at - 20 || ((at || length) && data[at + 20 + length])) return -EINVAL;
		property = adbhide_u32(data + at + 4);
		if (property) {
			if (property & 3 || property > used || used - property < 97) return -EINVAL;
			if (adbhide_u32(data + property) & 1) return -EAGAIN;
			if (!memchr(data + property + 96, 0, used - property - 96)) return -EINVAL;
		}
		for (edge = 8; edge <= 16; edge += 4) {
			u32 child = adbhide_u32(data + at + edge);
			if (child) {
				if (depth == 64) return -E2BIG;
				stack[depth++] = child;
			}
		}
	}
	return 0;
}


struct adbhide_dirent64 {
	u64 ino;
	s64 off;
	u16 reclen;
	u8 type;
	char name[];
};

/* Validate the entire kernel result before moving any records. */
static inline long adbhide_filter_dirents(void *buffer, size_t length)
{
	size_t at = 0, out = 0;
	const size_t header = offsetof(struct adbhide_dirent64, name);
	while (at < length) {
		struct adbhide_dirent64 *d = (void *)((char *)buffer + at);
		if (length - at < header + 1 || d->reclen < header + 1 ||
		    d->reclen > length - at || (d->reclen & 7) ||
		    !memchr(d->name, 0, d->reclen - header)) return -EINVAL;
		at += d->reclen;
	}
	for (at = 0; at < length;) {
		struct adbhide_dirent64 *d = (void *)((char *)buffer + at);
		size_t size = d->reclen;
		if (strcmp(d->name, "adbd")) {
			memmove((char *)buffer + out, d, size);
			out += size;
		}
		at += size;
	}
	return (long)out;
}

/* Android prop_area v2, short values only. The returned view is private to the caller. */
static inline int adbhide_mask_property(void *buffer, size_t size,
				       const char *key, const char *value)
{
	u8 *bytes = buffer;
	u32 used, magic, version;
	size_t key_size = strlen(key) + 1, value_size = strlen(value), at;
	int matches = 0;
	if (size < 128 || value_size > 91) return -EINVAL;
	memcpy(&used, bytes, 4);
	memcpy(&magic, bytes + 8, 4);
	memcpy(&version, bytes + 12, 4);
	if (magic != 0x504f5250 || version != 0xfc6ed0ab || used > size - 128)
		return -EINVAL;
	for (at = 128 + 96; at + key_size <= 128 + used; at += 4) {
		u32 serial;
		size_t record = at - 96, old_size;
		if (memcmp(bytes + at, key, key_size)) continue;
		memcpy(&serial, bytes + record, 4);
		old_size = serial >> 24;
		if ((serial & 0x10001) || old_size > 91 || bytes[record + 4 + old_size])
			return -EAGAIN;
		if (++matches != 1) return -EINVAL;
		memset(bytes + record + 4, 0, 92);
		memcpy(bytes + record + 4, value, value_size);
		serial = (u32)(value_size << 24) | ((serial + 2) & 0x00fffffe);
		memcpy(bytes + record, &serial, 4);
	}
	return matches;
}
#endif
