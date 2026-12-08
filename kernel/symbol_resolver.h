/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADBHIDE_SYMBOL_RESOLVER_H
#define ADBHIDE_SYMBOL_RESOLVER_H
#include <linux/kallsyms.h>
static inline unsigned long find_kernel_symbol_exact(const char *name)
{
	return kallsyms_lookup_name(name);
}
#endif
