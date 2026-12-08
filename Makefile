PREFIX ?= /data/data/com.termux/files/usr
KDIR ?= $(CURDIR)/.build/ddk/opt/ddk/kdir/android16-6.12
CC := clang

.PHONY: all module test loader probe clean
all: test loader probe module

out:
	mkdir -p out

out/policy_test: tests/policy_test.c kernel/policy.h | out
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@

test: out/policy_test
	./out/policy_test
	python tests/scope_test.py

loader: | out
	$(CC) --target=aarch64-linux-android -O2 -fno-stack-protector -fno-builtin -nostdlib -static -Wl,-e,_start tools/adbhide_insmod.c -o out/adbhide_insmod

probe: | out
	$(CC) -O2 -Wall -Wextra -Werror tests/probe.c -o out/adbhide_probe

module:
	$(MAKE) -C $(KDIR) M=$(CURDIR)/kernel ARCH=arm64 CC=clang HOSTCC=clang HOSTCXX=clang++ LLVM=1 LLVM_IAS=1 CONFIG_DEBUG_INFO_BTF_MODULES= SHELL=$(PREFIX)/bin/bash modules -j4

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR)/kernel ARCH=arm64 clean
