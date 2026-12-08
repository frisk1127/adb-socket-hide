// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <sys/system_properties.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	char before[PROP_VALUE_MAX] = {0}, after[PROP_VALUE_MAX] = {0};
	char *end;
	unsigned long target;
	int status;
	if (getuid() != 0) return 2;
	if (argc != 2) { fprintf(stderr, "Usage: inherit_probe UID\n"); return 2; }
	errno = 0;
	target = strtoul(argv[1], &end, 10);
	if (errno || end == argv[1] || *end || target > 4294967294UL || target % 100000 < 10000) return 2;
	__system_property_get("persist.sys.usb.config", before);
	pid_t child = fork();
	if (child < 0) return 2;
	if (!child) {
		if (setresuid((uid_t)target, (uid_t)target, (uid_t)target)) _exit(3);
		__system_property_get("persist.sys.usb.config", after);
		printf("child_uid=%u inherited_value=%s\n", (unsigned)getuid(), after);
		fflush(stdout);
		_exit(strcmp(after, "mtp") ? 4 : 0);
	}
	if (waitpid(child, &status, 0) != child) return 5;
	__system_property_get("persist.sys.usb.config", after);
	printf("root_before=%s root_after=%s child_status=%d\n", before, after, status);
	return status || strcmp(before, after);
}
