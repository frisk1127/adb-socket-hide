// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>
#include "uid_scope.h"
#include "uid_scope_policy.h"

static struct adb_uid_set __rcu *active_scope;
static DEFINE_MUTEX(scope_lock);
static atomic64_t generation = ATOMIC64_INIT(0);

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
	synchronize_rcu();
	kfree(old);
	mutex_unlock(&scope_lock);
}

static const struct kernel_param_ops scope_ops = {.set = set_scope, .get = get_scope, .free = free_scope};
module_param_cb(target_uids, &scope_ops, NULL, 0600);
MODULE_PARM_DESC(target_uids, "Atomic live UID scope; empty clears the scope");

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

u64 adb_scope_generation(void) { return atomic64_read(&generation); }
