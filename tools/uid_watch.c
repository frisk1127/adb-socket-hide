// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static void stop_handler(int sig) { (void)sig; stopping = 1; }
static long long now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int apply(const char *script)
{
	int status;
	pid_t child = fork();
	if (child < 0) return -1;
	if (!child) { execl("/system/bin/sh", "sh", script, (char *)NULL); _exit(127); }
	for (;;) {
		if (stopping) kill(child, SIGTERM);
		if (waitpid(child, &status, 0) == child) return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
		if (errno != EINTR) return -1;
	}
}

int main(int argc, char **argv)
{
	char directory[PATH_MAX], script[PATH_MAX], lockpath[PATH_MAX], pidpath[PATH_MAX];
	char events[8192] __attribute__((aligned(__alignof__(struct inotify_event))));
	struct sigaction action = {.sa_handler = stop_handler};
	int fd, lockfd, result = 0;
	long long deadline = 0;
	if (argc != 2 || !realpath(argv[1], directory)) return 2;
#define PATH(out, suffix) if (snprintf(out, sizeof(out), "%s/%s", directory, suffix) >= (int)sizeof(out)) return 2
	PATH(script, "reload.sh"); PATH(lockpath, ".uid-watch.lock"); PATH(pidpath, ".uid-watch.pid");
	lockfd = open(lockpath, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (lockfd < 0) return 2;
	if (flock(lockfd, LOCK_EX | LOCK_NB)) { int error = errno; close(lockfd); return error == EWOULDBLOCK ? 0 : 2; }
	fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
	if (fd < 0) { close(lockfd); return 2; }
	if (inotify_add_watch(fd, directory, IN_CLOSE_WRITE | IN_MOVED_TO | IN_MOVED_FROM | IN_DELETE | IN_CREATE | IN_DELETE_SELF | IN_MOVE_SELF) < 0) {
		close(fd); close(lockfd); return 2;
	}
	int pidfd = open(pidpath, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (pidfd < 0) { close(fd); close(lockfd); return 2; }
	dprintf(pidfd, "%ld\n", (long)getpid()); close(pidfd);
	sigemptyset(&action.sa_mask);
	sigaction(SIGTERM, &action, NULL); sigaction(SIGINT, &action, NULL);
	setvbuf(stdout, NULL, _IOLBF, 0); setvbuf(stderr, NULL, _IOLBF, 0);
	printf("Watching %s/uids.txt\n", directory);
	/* The watch is installed before the first read, so startup edits cannot be lost. */
	printf("Initial reload result=%d\n", apply(script));
	while (!stopping) {
		struct pollfd pfd = {.fd = fd, .events = POLLIN};
		int timeout = deadline ? (int)(deadline - now_ms()) : -1;
		if (deadline && timeout < 0) timeout = 0;
		int rc = poll(&pfd, 1, timeout);
		if (rc < 0) { if (errno == EINTR) continue; result = 1; break; }
		if (rc > 0) {
			ssize_t length;
			while ((length = read(fd, events, sizeof(events))) > 0) {
				for (size_t offset = 0; offset + sizeof(struct inotify_event) <= (size_t)length;) {
					struct inotify_event *event = (void *)(events + offset);
					size_t size = sizeof(*event) + event->len;
					if (size > (size_t)length - offset) { result = 1; stopping = 1; break; }
					if (event->mask & (IN_DELETE_SELF | IN_MOVE_SELF | IN_IGNORED)) stopping = 1;
					if (event->mask & IN_Q_OVERFLOW) deadline = now_ms() + 200;
					if (event->len && !strcmp(event->name, "uids.txt")) deadline = now_ms() + 200;
					if (event->len && (!strcmp(event->name, "disable") || !strcmp(event->name, "remove")) &&
					    (event->mask & (IN_CREATE | IN_MOVED_TO | IN_CLOSE_WRITE))) {
						apply(script); stopping = 1;
					}
					offset += size;
				}
			}
		}
		if (!stopping && deadline && now_ms() >= deadline) {
			deadline = 0;
			printf("Reload result=%d\n", apply(script));
		}
	}
	unlink(pidpath);
	close(fd); close(lockfd);
	return result;
}
