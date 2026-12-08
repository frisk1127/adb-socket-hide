PREFIX ?= /data/data/com.termux/files/usr
KDIR ?= $(CURDIR)/.build/ddk/opt/ddk/kdir/android16-6.12
CC := clang

.PHONY: all module test loader probe watcher clean
all: test loader probe watcher module

out:
	mkdir -p out

out/policy_test: tests/policy_test.c kernel/policy.h | out
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@

out/uid_scope_test: tests/uid_scope_test.c kernel/uid_scope_policy.h | out
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@

test: out/policy_test out/uid_scope_test watcher
	./out/policy_test
	./out/uid_scope_test
	python tests/scope_test.py
	python tests/watcher_test.py

loader: | out
	$(CC) --target=aarch64-linux-android -O2 -fno-stack-protector -fno-builtin -nostdlib -static -Wl,-e,_start tools/adbhide_insmod.c -o out/adbhide_insmod

probe: | out
	$(CC) -O2 -Wall -Wextra -Werror tests/probe.c -o out/adbhide_probe

watcher: | out
	$(CC) -O2 -Wall -Wextra -Werror tools/uid_watch.c -o out/uid_watch

module:
	$(MAKE) -C $(KDIR) M=$(CURDIR)/kernel ARCH=arm64 CC=clang HOSTCC=clang HOSTCXX=clang++ LLVM=1 LLVM_IAS=1 CONFIG_DEBUG_INFO_BTF_MODULES= SHELL=$(PREFIX)/bin/bash modules -j4

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR)/kernel ARCH=arm64 clean
