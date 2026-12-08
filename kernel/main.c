// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/cred.h>
#include <linux/atomic.h>
#include <linux/delay.h>
#include <linux/fdtable.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/fs_struct.h>
#include <linux/kallsyms.h>
#include <linux/net.h>
#include <linux/namei.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>
#include <linux/shmem_fs.h>
#include <linux/slab.h>
#include <linux/socket.h>
#include <linux/uaccess.h>
#include <linux/un.h>
#include <net/sock.h>
#include <asm/ptrace.h>
#include <asm/unistd.h>
#include "patch_memory.h"
#include "policy.h"
#include "property_views.h"
#include "uid_scope.h"

static bool enabled;
module_param(enabled, bool, 0600);
MODULE_PARM_DESC(enabled, "Enable hiding for the configured application UIDs");
static bool ready;
module_param(ready, bool, 0400);
static bool mask_properties;
module_param(mask_properties, bool, 0600);
MODULE_PARM_DESC(mask_properties, "Experimental per-open ADB property snapshots");

typedef long (*syscall_fn)(const struct pt_regs *);
static syscall_fn *table;
static atomic_t inflight = ATOMIC_INIT(0);
static atomic64_t hidden_paths = ATOMIC64_INIT(0);
static atomic64_t hidden_connects = ATOMIC64_INIT(0);

static int get_stats(char *buffer, const struct kernel_param *parameter)
{
	return scnprintf(buffer, PAGE_SIZE, "paths=%lld connects=%lld property_views=%lld property_failures=%lld remaps=%lld remap_failures=%lld scope_count=%u scope_generation=%llu\n",
		(long long)atomic64_read(&hidden_paths), (long long)atomic64_read(&hidden_connects),
		(long long)atomic64_read(&property_views), (long long)atomic64_read(&property_failures),
		(long long)atomic64_read(&property_remaps), (long long)atomic64_read(&remap_failures),
		adb_scope_count(), (unsigned long long)adb_scope_generation());
}
static const struct kernel_param_ops stats_ops = {.get = get_stats};
module_param_cb(stats, &stats_ops, NULL, 0400);

static bool selected(void)
{
	unsigned int uid = __kuid_val(current_uid());
	if (!READ_ONCE(ready) || !READ_ONCE(enabled) || uid % 100000 < 10000) return false;
	return adb_scope_contains(uid);
}

static int adbhide_file_path(struct file *file, char *buffer, size_t size)
{
	char *name = d_path(&file->f_path, buffer, size);
	if (IS_ERR(name)) return PTR_ERR(name);
	memmove(buffer, name, strlen(name) + 1);
	return 0;
}

static bool hidden_path(int dirfd, const char __user *name)
{
	char buffer[ADBHIDE_PATH_LIMIT], *resolved;
	struct path path;
	bool hide;
	if (user_path_at(dirfd, name, LOOKUP_FOLLOW, &path)) return false;
	resolved = d_path(&path, buffer, sizeof(buffer));
	hide = !IS_ERR(resolved) && !strcmp(resolved, "/dev/socket/adbd");
	path_put(&path);
	return hide;
}

static long __nocfi call_original(syscall_fn original, const struct pt_regs *regs)
{
	return original(regs);
}

static syscall_fn real_connect, real_getdents, real_fstatat, real_statx;
static syscall_fn real_setresuid;
static syscall_fn real_openat, real_openat2, real_faccessat, real_faccessat2, real_readlinkat;

static long __nocfi wrapped_connect(const struct pt_regs *regs)
{
	struct sockaddr_un address;
	struct socket *socket;
	long ret;
	int length = (int)regs->regs[2], error;
	bool hide = false, abstract = false;
	atomic_inc(&inflight);
	if (selected() && length > offsetof(struct sockaddr_un, sun_path) &&
	    length <= sizeof(address) &&
	    !copy_from_user(&address, (void __user *)regs->regs[1], length) &&
	    address.sun_family == AF_UNIX) {
		int namesize = length - offsetof(struct sockaddr_un, sun_path);
		abstract = address.sun_path[0] == 0;
		if (abstract)
			hide = namesize == sizeof("jdwp-control") &&
			       !memcmp(address.sun_path + 1, "jdwp-control", sizeof("jdwp-control") - 1);
		else if (memchr(address.sun_path, 0, namesize))
			hide = !strcmp(address.sun_path, "/dev/socket/adbd");
		if (hide) {
			socket = sockfd_lookup((int)regs->regs[0], &error);
			hide = socket && socket->sk && socket->sk->sk_family == AF_UNIX &&
			       socket->type == SOCK_SEQPACKET;
			if (socket) sockfd_put(socket);
		}
	}
	if (hide) {
		atomic64_inc(&hidden_connects);
		ret = abstract ? -ECONNREFUSED : -ENOENT;
	} else ret = call_original(real_connect, regs);
	atomic_dec(&inflight);
	return ret;
}

static noinline long __nocfi path_call(const struct pt_regs *regs, syscall_fn original, bool open)
{
	bool target = selected();
	long ret;
	atomic_inc(&inflight);
	if (target && hidden_path((int)regs->regs[0], (const char __user *)regs->regs[1])) {
		atomic64_inc(&hidden_paths);
		ret = -ENOENT;
	} else {
		ret = call_original(original, regs);
		if (target && open && mask_properties && ret >= 0) adbhide_property_fd(ret);
	}
	atomic_dec(&inflight);
	return ret;
}

#define PATH_WRAPPER(name, is_open) \
static long __nocfi wrapped_##name(const struct pt_regs *regs) \
{ if (!regs->regs[1]) return call_original(real_##name, regs); \
  return path_call(regs, real_##name, is_open); }
PATH_WRAPPER(fstatat, false)
PATH_WRAPPER(statx, false)
PATH_WRAPPER(openat, true)
PATH_WRAPPER(openat2, true)
PATH_WRAPPER(faccessat, false)
PATH_WRAPPER(faccessat2, false)
PATH_WRAPPER(readlinkat, false)

static long __nocfi wrapped_getdents(const struct pt_regs *regs)
{
	char path[ADBHIDE_PATH_LIMIT];
	struct file *file;
	long ret, filtered;
	bool filter = false;
	void *buffer;
	atomic_inc(&inflight);
	file = selected() ? fget((int)regs->regs[0]) : NULL;
	if (file) {
		filter = !adbhide_file_path(file, path, sizeof(path)) && !strcmp(path, "/dev/socket");
		fput(file);
	}
	for (;;) {
		ret = call_original(real_getdents, regs);
		if (!filter || ret <= 0 || ret > regs->regs[2] || ret > 1024 * 1024) break;
		buffer = kvmalloc(ret, GFP_KERNEL);
		if (!buffer) break;
		if (copy_from_user(buffer, (void __user *)regs->regs[1], ret)) {
			kvfree(buffer); break;
		}
		filtered = adbhide_filter_dirents(buffer, ret);
		if (filtered >= 0 && filtered < ret) {
			if (copy_to_user((void __user *)regs->regs[1], buffer, filtered)) ret = -EFAULT;
			else ret = filtered;
		}
		kvfree(buffer);
		if (ret) break;
	}
	atomic_dec(&inflight);
	return ret;
}

static long __nocfi wrapped_setresuid(const struct pt_regs *regs)
{
	uid_t before = __kuid_val(current_uid());
	long ret;
	atomic_inc(&inflight);
	ret = call_original(real_setresuid, regs);
	if (!ret && before == 0 && selected() && READ_ONCE(mask_properties))
		adbhide_remap_inherited();
	atomic_dec(&inflight);
	return ret;
}

struct hook {
	unsigned int nr;
	syscall_fn replacement;
	syscall_fn *original;
	struct module *owner;
	syscall_fn saved_entry;
	const char *previous_symbol;
};
#define HOOK(nr, name) {nr, wrapped_##name, &real_##name, NULL, NULL, "real_" #name}
static struct hook hooks[] = {
	HOOK(__NR_connect, connect), HOOK(__NR_getdents64, getdents),
	HOOK(__NR_newfstatat, fstatat), HOOK(__NR_statx, statx),
	HOOK(__NR_openat, openat), HOOK(__NR_openat2, openat2),
	HOOK(__NR_faccessat, faccessat), HOOK(__NR_faccessat2, faccessat2),
	HOOK(__NR_readlinkat, readlinkat), HOOK(__NR_setresuid, setresuid),
};

static int __init adbhide_init(void)
{
	unsigned int i;
	int error;
	bool requested = enabled;
	WRITE_ONCE(enabled, false);
	if (!adb_scope_count()) return -EINVAL;
	table = (void *)kallsyms_lookup_name("sys_call_table");
	if (!table) return -ENOENT;
	error = ksu_patch_memory_init();
	if (error) return error;
	for (i = 0; i < ARRAY_SIZE(hooks); i++) {
		hooks[i].saved_entry = READ_ONCE(table[hooks[i].nr]);
		*hooks[i].original = hooks[i].saved_entry;
		if (!*hooks[i].original) { error = -ENOENT; goto release_owners; }
		preempt_disable();
		hooks[i].owner = __module_address((unsigned long)*hooks[i].original);
		if (hooks[i].owner && !try_module_get(hooks[i].owner)) {
			hooks[i].owner = NULL;
			preempt_enable();
			error = -EBUSY;
			goto release_owners;
		}
		preempt_enable();
		if (hooks[i].owner && (!strcmp(hooks[i].owner->name, "adb_socket_hide") ||
				       !strcmp(hooks[i].owner->name, "adb_socket_hide_v012"))) {
			char symbol[128];
			unsigned long slot;
			snprintf(symbol, sizeof(symbol), "%s:%s", hooks[i].owner->name, hooks[i].previous_symbol);
			slot = kallsyms_lookup_name(symbol);
			if (!slot || !READ_ONCE(*(syscall_fn *)slot)) { error = -ENOENT; goto release_owners; }
			*hooks[i].original = READ_ONCE(*(syscall_fn *)slot);
		}
	}
	for (i = 0; i < ARRAY_SIZE(hooks); i++) {
		error = ksu_patch_text(&table[hooks[i].nr], &hooks[i].replacement,
				       sizeof(syscall_fn), KSU_PATCH_TEXT_FLUSH_DCACHE);
		if (error) goto rollback;
	}
	WRITE_ONCE(ready, true);
	WRITE_ONCE(enabled, requested);
	pr_info("adb_socket_hide: native arm64 hooks installed, targets=%u, properties=%d, enabled=%d\n",
		adb_scope_count(), mask_properties, enabled);
	return 0;
rollback:
	/* The failing write is included: a partial store must not leave a dangling hook. */
	i++;
	while (i) {
		struct hook *h = &hooks[--i];
		if (ksu_patch_text(&table[h->nr], &h->saved_entry, sizeof(syscall_fn), KSU_PATCH_TEXT_FLUSH_DCACHE)) {
			pr_err("adb_socket_hide: rollback failed; disabled module retained until reboot\n");
			return 0;
		}
	}
	synchronize_rcu_tasks();
	while (atomic_read(&inflight)) msleep(20);
	synchronize_rcu_tasks();
release_owners:
	for (i = 0; i < ARRAY_SIZE(hooks); i++)
		if (hooks[i].owner) { module_put(hooks[i].owner); hooks[i].owner = NULL; }
	return error;
}

/* Reboot removes the hooks. Omitting module_exit prevents unsafe live unloading. */
module_init(adbhide_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Per-UID ADB socket hiding for arm64 Android 16 GKI 6.12");
MODULE_VERSION("0.2.0-hot");
MODULE_IMPORT_NS(VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver);

struct layout_record { char type[32]; char member[48]; u32 offset; u32 size; };
#define FIELD(t, m) {#t, #m, offsetof(struct t, m), sizeof(((struct t *)0)->m)}
#define SIZE(t) {#t, "$size", 0, sizeof(struct t)}
static const struct layout_record layout[] __used __section(".adbhide.layout") = {
	SIZE(module), FIELD(module, name), FIELD(module, init), FIELD(module, arch),
	FIELD(task_struct, cred), FIELD(task_struct, thread_info), FIELD(thread_info, preempt_count),
	FIELD(cred, uid), FIELD(mm_struct, pgd), FIELD(task_struct, mm),
	SIZE(mutex), FIELD(mutex, owner), SIZE(kernel_param_ops), FIELD(kernel_param_ops, set),
	FIELD(kernel_param_ops, get), FIELD(kernel_param_ops, free),
	FIELD(mm_struct, mm_users), FIELD(mm_struct, mmap_lock), SIZE(rw_semaphore),
	FIELD(vm_area_struct, vm_start), FIELD(vm_area_struct, vm_end), FIELD(vm_area_struct, vm_file),
	FIELD(vm_area_struct, vm_pgoff), FIELD(vm_area_struct, vm_flags),
	FIELD(file, f_path), FIELD(file, f_mode), FIELD(file, f_flags), FIELD(file, f_inode),
	FIELD(path, dentry), FIELD(path, mnt), FIELD(inode, i_size), FIELD(inode, i_mode),
	FIELD(inode, i_uid), FIELD(inode, i_gid), FIELD(socket, sk), FIELD(socket, file), FIELD(socket, type),
	FIELD(sock, __sk_common), FIELD(sock_common, skc_family), FIELD(pt_regs, regs),
};
