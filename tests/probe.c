// SPDX-License-Identifier: GPL-2.0-only
#include <dirent.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <sys/un.h>
#include <unistd.h>

static int connect_errno(const char *name, int invalid_fd)
{
	struct sockaddr_un address = {.sun_family = AF_UNIX};
	size_t length = strlen(name);
	int fd = invalid_fd ? -1 : socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0 && !invalid_fd) return errno;
	memcpy(address.sun_path + 1, name, length);
	int rc = connect(fd, (struct sockaddr *)&address, offsetof(struct sockaddr_un, sun_path) + 1 + length);
	int result = rc == 0 ? 0 : errno;
	if (fd >= 0) close(fd);
	return result;
}

int main(int argc, char **argv)
{
	struct stat st;
	DIR *directory;
	struct dirent *entry;
	int found = 0;
	int sockets = argc < 2 || strcmp(argv[1], "--properties");
	int properties = argc < 2 || strcmp(argv[1], "--sockets");
	printf("uid=%u\n", (unsigned)getuid());
	if (sockets) {
	printf("adbd_stat_errno=%d\n", stat("/dev/socket/adbd", &st) == 0 ? 0 : errno);
	printf("absent_control_errno=%d\n", stat("/dev/socket/adbhide_absent_control", &st) == 0 ? 0 : errno);
	directory = opendir("/dev/socket");
	if (directory) {
		while ((entry = readdir(directory))) if (!strcmp(entry->d_name, "adbd")) found = 1;
		closedir(directory);
		printf("adbd_in_listing=%d\n", found);
	} else printf("listing_errno=%d\n", errno);
	printf("jdwp_connect_errno=%d\n", connect_errno("jdwp-control", 0));
	printf("absent_connect_errno=%d\n", connect_errno("adbhide_absent_control", 0));
	printf("invalid_fd_errno=%d\n", connect_errno("jdwp-control", 1));
	}
	if (!properties) return 0;
	const char *keys[] = {"init.svc.adbd", "sys.usb.state", "sys.usb.config", "persist.sys.usb.config"};
	for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
		char value[PROP_VALUE_MAX] = {0}, command[128], external[128] = {0};
		__system_property_get(keys[i], value);
		printf("native:%s=%s\n", keys[i], value);
		snprintf(command, sizeof(command), "/system/bin/getprop %s", keys[i]);
		FILE *pipe = popen(command, "r");
		if (pipe) {
			if (fgets(external, sizeof(external), pipe)) external[strcspn(external, "\r\n")] = 0;
			pclose(pipe);
			printf("exec:%s=%s\n", keys[i], external);
		}
	}
	return 0;
}
