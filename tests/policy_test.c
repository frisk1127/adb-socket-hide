// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../kernel/policy.h"


static size_t record(unsigned char *buffer, const char *name, u64 inode)
{
	struct adbhide_dirent64 *d = (void *)buffer;
	size_t length = (offsetof(struct adbhide_dirent64, name) + strlen(name) + 8) & ~(size_t)7;
	memset(buffer, 0, length);
	d->ino = inode;
	d->off = inode * 64;
	d->reclen = length;
	d->type = 12;
	strcpy(d->name, name);
	return length;
}

static void test_dirents(void)
{
	unsigned char data[256], saved[256];
	size_t a = record(data, "adbd", 1);
	size_t b = record(data + a, "logd", 2);
	size_t c = record(data + a + b, "adbd-extra", 3);
	assert(adbhide_filter_dirents(data, a + b + c) == (long)(b + c));
	assert(((struct adbhide_dirent64 *)data)->ino == 2);
	assert(!strcmp(((struct adbhide_dirent64 *)(data + b))->name, "adbd-extra"));
	a = record(data, "adbd", 1);
	assert(adbhide_filter_dirents(data, a) == 0);
	b = record(data + a, "logd", 2);
	((struct adbhide_dirent64 *)(data + a))->reclen = 0;
	memcpy(saved, data, a + b);
	assert(adbhide_filter_dirents(data, a + b) == -EINVAL);
	assert(!memcmp(saved, data, a + b));
	assert(adbhide_filter_dirents(data, 3) == -EINVAL);
}

static void put32(void *p, u32 value) { memcpy(p, &value, 4); }

static void test_properties(void)
{
	unsigned char data[512] = {0}, saved[512];
	u32 serial;
	put32(data, 300);
	put32(data + 8, 0x504f5250);
	put32(data + 12, 0xfc6ed0ab);
	put32(data + 160, 7U << 24);
	memcpy(data + 164, "running", 8);
	memcpy(data + 256, "init.svc.adbd", 14);
	memcpy(saved, data, sizeof(data));
	assert(adbhide_mask_property(data, sizeof(data), "init.svc.adbd", "stopped") == 1);
	assert(!strcmp((char *)data + 164, "stopped"));
	memcpy(&serial, data + 160, 4);
	assert((serial >> 24) == 7 && !(serial & 1));
	assert(!memcmp(data, saved, 160));
	assert(!memcmp(data + 256, saved + 256, sizeof(data) - 256));
	assert(adbhide_mask_property(data, sizeof(data), "init.svc.other", "stopped") == 0);
	put32(data + 160, (7U << 24) | 1);
	assert(adbhide_mask_property(data, sizeof(data), "init.svc.adbd", "stopped") == -EAGAIN);
	put32(data + 8, 0);
	assert(adbhide_mask_property(data, sizeof(data), "init.svc.adbd", "stopped") == -EINVAL);
	assert(adbhide_mask_property(data, 12, "init.svc.adbd", "stopped") == -EINVAL);
}

static void test_snapshot(void)
{
	unsigned char data[512] = {0};
	put32(data, 300);
	put32(data + 8, 0x504f5250);
	put32(data + 12, 0xfc6ed0ab);
	put32(data + 128 + 16, 32);
	put32(data + 160, 4);
	put32(data + 164, 64);
	memcpy(data + 180, "init", 5);
	put32(data + 192, 7U << 24);
	memcpy(data + 196, "running", 8);
	memcpy(data + 288, "init.svc.adbd", 14);
	data[128 + 20] = 3; /* The root has no name; resetprop may pack the next node here. */
	assert(!adbhide_validate_snapshot(data, sizeof(data)));
	put32(data + 192, (7U << 24) | 1);
	assert(adbhide_validate_snapshot(data, sizeof(data)) == -EAGAIN);
	put32(data + 192, 7U << 24);
	put32(data + 160 + 16, 32);
	assert(adbhide_validate_snapshot(data, sizeof(data)) == -EINVAL);
}

int main(int argc, char **argv)
{
	if (argc == 3) {
		unsigned char *data = malloc(131072);
		if (!data || fread(data, 1, 131072, stdin) != 131072) return 2;
		int valid = adbhide_validate_snapshot(data, 131072);
		if (valid) { printf("Snapshot validation failed: %d\n", valid); free(data); return 1; }
		int count = adbhide_mask_property(data, 131072, argv[1], argv[2]);
		printf("Property format validation: %d matching record(s)\n", count);
		free(data);
		return count == 1 ? 0 : 1;
	}
	test_dirents();
	test_properties();
	test_snapshot();
	puts("PASS: directory filtering, malformed records, property format and dirty serials");
	return 0;
}
