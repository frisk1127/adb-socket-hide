// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdio.h>
#include "../kernel/uid_scope_policy.h"

int main(void)
{
	struct adb_uid_set set;
	char text[600];
	const char *invalid[] = {"0", "9999", "101000", "-1", "+10001", "4294967295",
		"4294967296", "10001,", ",10001", "10001,,10002", "10001 10002", "10001,broken"};
	assert(!adb_parse_scope("10001, 10002,10001", &set));
	assert(set.count == 2 && set.uids[0] == 10001 && set.uids[1] == 10002);
	assert(!adb_parse_scope("\n", &set) && !set.count);
	assert(!adb_parse_scope("110001,99910001", &set) && set.count == 2);
	for (unsigned i = 0; i < sizeof(invalid) / sizeof(*invalid); i++)
		assert(adb_parse_scope(invalid[i], &set) < 0);
	unsigned length = 0;
	for (unsigned i = 0; i < 32; i++) length += snprintf(text + length, sizeof(text) - length, "%s%u", i ? "," : "", 10000 + i);
	assert(!adb_parse_scope(text, &set) && set.count == 32);
	snprintf(text + length, sizeof(text) - length, ",10032");
	assert(adb_parse_scope(text, &set) == -E2BIG);
	memset(text, '1', 513); text[513] = 0;
	assert(adb_parse_scope(text, &set) == -E2BIG);
	puts("PASS: kernel scope parser, limits, empty scope and invalid inputs");
	return 0;
}
