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

	assert(!adb_uid_is_isolated(10501));
	assert(!adb_uid_is_isolated(89999));
	assert(adb_uid_is_isolated(90000));
	assert(adb_uid_is_isolated(90021));
	assert(adb_uid_is_isolated(98999));
	assert(adb_uid_is_isolated(99000));
	assert(adb_uid_is_isolated(99999));
	assert(!adb_uid_is_isolated(100000));
	assert(adb_uid_is_isolated(190021));
	assert(adb_uid_is_isolated(199207));

	struct adb_pkg_set pkgs;
	const char *invalid_pkgs[] = {"nopackagedot", ".leading.dot", "trailing.dot.", "a..b",
		"com.example/bad", "com.example-bad", "com.example,", ",com.example",
		"com.a,,com.b", "com.a com.b", "com.example$1"};
	assert(!adb_parse_pkgs("io.github.vvb2060.mahoshojo, com.example.app,io.github.vvb2060.mahoshojo\n", &pkgs));
	assert(pkgs.count == 2);
	assert(!strcmp(pkgs.pkgs[0], "io.github.vvb2060.mahoshojo"));
	assert(!strcmp(pkgs.pkgs[1], "com.example.app"));
	assert(!adb_parse_pkgs(" \n", &pkgs) && !pkgs.count);
	for (unsigned i = 0; i < sizeof(invalid_pkgs) / sizeof(*invalid_pkgs); i++)
		assert(adb_parse_pkgs(invalid_pkgs[i], &pkgs) < 0);
	char long_pkg[140];
	memset(long_pkg, 'a', 127);
	long_pkg[3] = '.';
	long_pkg[127] = '\0';
	assert(!adb_parse_pkgs(long_pkg, &pkgs) && pkgs.count == 1);
	long_pkg[127] = 'a';
	long_pkg[128] = '\0';
	assert(adb_parse_pkgs(long_pkg, &pkgs) == -E2BIG);
	char many_pkgs[2100];
	unsigned pkg_len = 0;
	for (unsigned i = 0; i < 64; i++)
		pkg_len += snprintf(many_pkgs + pkg_len, sizeof(many_pkgs) - pkg_len, "%sp.a%u", i ? "," : "", i);
	assert(!adb_parse_pkgs(many_pkgs, &pkgs) && pkgs.count == 64);
	snprintf(many_pkgs + pkg_len, sizeof(many_pkgs) - pkg_len, ",p.a64");
	assert(adb_parse_pkgs(many_pkgs, &pkgs) == -E2BIG);

	assert(adb_dname_is_app_artifact("base.apk"));
	assert(adb_dname_is_app_artifact("base.odex"));
	assert(adb_dname_is_app_artifact("base.vdex"));
	assert(adb_dname_is_app_artifact("libmahoshojo.so"));
	assert(!adb_dname_is_app_artifact(".apk"));
	assert(!adb_dname_is_app_artifact("adbd"));
	assert(!adb_dname_is_app_artifact("font.ttf"));
	assert(!adb_dname_is_app_artifact(""));

	assert(!adb_parse_pkgs("io.github.vvb2060.mahoshojo,com.foo.bar", &pkgs));
	assert(adb_path_matches_pkgs("/data/app/~~6VPuRQwtyuJCHRCOuhJGpQ==/io.github.vvb2060.mahoshojo-Tmje59MNmkHKcZPB-weLzw==/base.apk", &pkgs));
	assert(adb_path_matches_pkgs("/data/app/com.foo.bar-1/oat/arm64/base.odex", &pkgs));
	assert(!adb_path_matches_pkgs("/data/app/~~abc/io.github.vvb2060.mahoshojo.extra-xyz/base.apk", &pkgs));
	assert(!adb_path_matches_pkgs("/data/app/~~abc/com.google.android.webview-xyz/base.apk", &pkgs));
	assert(!adb_path_matches_pkgs("/data/app/~~abc/io.github.vvb2060.mahoshojo/base.apk", &pkgs));
	assert(!adb_path_matches_pkgs("/system/app/com.foo.bar-1/base.apk", &pkgs));
	assert(!adb_path_matches_pkgs("/data/app/~~abc/com.foo.bar-1", &pkgs));

	puts("PASS: kernel scope parser, package matcher, isolated UID checks and limits");
	return 0;
}
