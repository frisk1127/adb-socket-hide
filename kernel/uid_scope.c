// SPDX-License-Identifier: GPL-2.0-only
#include <linux/atomic.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>
#include "uid_scope.h"
#include "uid_scope_policy.h"

#define ADB_ISO_MAX 64
#define ADB_ISO_PROPS_BIT (1ULL << 63)

static struct adb_uid_set __rcu *active_scope;
static struct adb_pkg_set __rcu *active_pkgs;
static DEFINE_MUTEX(scope_lock);
static DEFINE_MUTEX(pkg_lock);
static DEFINE_MUTEX(iso_lock);
static atomic64_t generation = ATOMIC64_INIT(0);
static u64 iso_slots[ADB_ISO_MAX];
static unsigned int iso_cursor;
static atomic_t iso_active = ATOMIC_INIT(0);

static u64 iso_key(pid_t tgid, uid_t uid)
{
	return ((u64)(u32)tgid << 32) | (u64)uid;
}

void adb_iso_clear_all(void)
{
	unsigned int i;
	mutex_lock(&iso_lock);
	for (i = 0; i < ADB_ISO_MAX; i++)
		WRITE_ONCE(iso_slots[i], 0);
	iso_cursor = 0;
	atomic_set(&iso_active, 0);
	mutex_unlock(&iso_lock);
}

void adb_iso_purge_uid(uid_t uid)
{
	unsigned int i, count = 0;
	if (!atomic_read(&iso_active)) return;
	mutex_lock(&iso_lock);
	for (i = 0; i < ADB_ISO_MAX; i++) {
		u64 value = READ_ONCE(iso_slots[i]);
		if (!value) continue;
		if ((u32)value == uid) WRITE_ONCE(iso_slots[i], 0);
		else count++;
	}
	atomic_set(&iso_active, (int)count);
	mutex_unlock(&iso_lock);
}

void adb_iso_add(pid_t tgid, uid_t uid, bool allow_props)
{
	u64 entry;
	unsigned int i, count = 0;
	int empty = -1;
	if (tgid <= 0 || !adb_uid_is_isolated(uid)) return;
	entry = iso_key(tgid, uid) | (allow_props ? ADB_ISO_PROPS_BIT : 0ULL);
	mutex_lock(&iso_lock);
	for (i = 0; i < ADB_ISO_MAX; i++) {
		u64 value = READ_ONCE(iso_slots[i]);
		if (!value) {
			if (empty < 0) empty = (int)i;
			continue;
		}
		if ((u32)value == uid || (pid_t)((value & ~ADB_ISO_PROPS_BIT) >> 32) == tgid) {
			WRITE_ONCE(iso_slots[i], 0);
			if (empty < 0) empty = (int)i;
		} else {
			count++;
		}
	}
	if (empty >= 0) {
		WRITE_ONCE(iso_slots[empty], entry);
		count++;
	} else {
		WRITE_ONCE(iso_slots[iso_cursor], entry);
		iso_cursor = (iso_cursor + 1) % ADB_ISO_MAX;
	}
	atomic_set(&iso_active, (int)count);
	mutex_unlock(&iso_lock);
}

bool adb_iso_lookup(pid_t tgid, uid_t uid, bool *allow_props)
{
	u64 wanted;
	unsigned int i;
	if (tgid <= 0 || !atomic_read(&iso_active)) return false;
	wanted = iso_key(tgid, uid);
	for (i = 0; i < ADB_ISO_MAX; i++) {
		u64 value = READ_ONCE(iso_slots[i]);
		if (!value) continue;
		if ((value & ~ADB_ISO_PROPS_BIT) == wanted) {
			if (allow_props) *allow_props = !!(value & ADB_ISO_PROPS_BIT);
			return true;
		}
	}
	return false;
}

unsigned int adb_iso_active_count(void)
{
	return (unsigned int)atomic_read(&iso_active);
}

static int set_scope(const char *text, const struct kernel_param *parameter)
{
	struct adb_uid_set parsed, *next, *old;
	int result = adb_parse_scope(text, &parsed);
	if (result) return result;
	next = kmemdup(&parsed, sizeof(parsed), GFP_KERNEL);
	if (!next) return -ENOMEM;
	mutex_lock(&scope_lock);
	old = rcu_dereference_protected(active_scope, lockdep_is_held(&scope_lock));
	if (old && !memcmp(old, next, sizeof(*next))) {
		mutex_unlock(&scope_lock);
		kfree(next);
		return 0;
	}
	rcu_assign_pointer(active_scope, next);
	atomic64_inc(&generation);
	adb_iso_clear_all();
	synchronize_rcu();
	kfree(old);
	mutex_unlock(&scope_lock);
	return 0;
}

static int get_scope(char *buffer, const struct kernel_param *parameter)
{
	struct adb_uid_set *set;
	unsigned int i;
	int length = 0;
	rcu_read_lock();
	set = rcu_dereference(active_scope);
	if (set) for (i = 0; i < set->count; i++)
		length += scnprintf(buffer + length, PAGE_SIZE - length, "%s%u", i ? "," : "", set->uids[i]);
	rcu_read_unlock();
	return length + scnprintf(buffer + length, PAGE_SIZE - length, "\n");
}

static void free_scope(void *argument)
{
	struct adb_uid_set *old;
	mutex_lock(&scope_lock);
	old = rcu_dereference_protected(active_scope, lockdep_is_held(&scope_lock));
	RCU_INIT_POINTER(active_scope, NULL);
	adb_iso_clear_all();
	synchronize_rcu();
	kfree(old);
	mutex_unlock(&scope_lock);
}

static const struct kernel_param_ops scope_ops = {.set = set_scope, .get = get_scope, .free = free_scope};
module_param_cb(target_uids, &scope_ops, NULL, 0600);
MODULE_PARM_DESC(target_uids, "Atomic live UID scope; empty clears the scope");

static int set_pkgs(const char *text, const struct kernel_param *parameter)
{
	struct adb_pkg_set *next, *old;
	int result;
	next = kzalloc(sizeof(*next), GFP_KERNEL);
	if (!next) return -ENOMEM;
	result = adb_parse_pkgs(text, next);
	if (result) {
		kfree(next);
		return result;
	}
	mutex_lock(&pkg_lock);
	old = rcu_dereference_protected(active_pkgs, lockdep_is_held(&pkg_lock));
	if (old && !memcmp(old, next, sizeof(*next))) {
		mutex_unlock(&pkg_lock);
		kfree(next);
		return 0;
	}
	rcu_assign_pointer(active_pkgs, next);
	adb_iso_clear_all();
	synchronize_rcu();
	kfree(old);
	mutex_unlock(&pkg_lock);
	return 0;
}

static int get_pkgs(char *buffer, const struct kernel_param *parameter)
{
	struct adb_pkg_set *set;
	unsigned int i;
	int length = 0;
	rcu_read_lock();
	set = rcu_dereference(active_pkgs);
	if (set) for (i = 0; i < set->count; i++)
		length += scnprintf(buffer + length, PAGE_SIZE - length, "%s%s", i ? "," : "", set->pkgs[i]);
	rcu_read_unlock();
	return length + scnprintf(buffer + length, PAGE_SIZE - length, "\n");
}

static void free_pkgs(void *argument)
{
	struct adb_pkg_set *old;
	mutex_lock(&pkg_lock);
	old = rcu_dereference_protected(active_pkgs, lockdep_is_held(&pkg_lock));
	RCU_INIT_POINTER(active_pkgs, NULL);
	adb_iso_clear_all();
	synchronize_rcu();
	kfree(old);
	mutex_unlock(&pkg_lock);
}

static const struct kernel_param_ops pkg_ops = {.set = set_pkgs, .get = get_pkgs, .free = free_pkgs};
module_param_cb(target_pkgs, &pkg_ops, NULL, 0600);
MODULE_PARM_DESC(target_pkgs, "Package names resolved from target_uids for dynamic isolated-process attribution");

bool adb_scope_contains(uid_t uid)
{
	struct adb_uid_set *set;
	unsigned int i;
	bool found = false;
	rcu_read_lock();
	set = rcu_dereference(active_scope);
	if (set) for (i = 0; i < set->count; i++) if (set->uids[i] == uid) { found = true; break; }
	rcu_read_unlock();
	return found;
}

unsigned int adb_scope_count(void)
{
	struct adb_uid_set *set;
	unsigned int count;
	rcu_read_lock();
	set = rcu_dereference(active_scope);
	count = set ? set->count : 0;
	rcu_read_unlock();
	return count;
}

unsigned int adb_pkg_count(void)
{
	struct adb_pkg_set *set;
	unsigned int count;
	rcu_read_lock();
	set = rcu_dereference(active_pkgs);
	count = set ? set->count : 0;
	rcu_read_unlock();
	return count;
}

bool adb_pkg_matches_path(const char *path)
{
	struct adb_pkg_set *set;
	bool matched = false;
	rcu_read_lock();
	set = rcu_dereference(active_pkgs);
	if (set) matched = !!adb_path_matches_pkgs(path, set);
	rcu_read_unlock();
	return matched;
}

u64 adb_scope_generation(void) { return atomic64_read(&generation); }
