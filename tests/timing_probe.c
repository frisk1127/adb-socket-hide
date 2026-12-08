// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static inline uint64_t ticks(void)
{
	uint64_t value;
	__asm__ volatile("isb; mrs %0, cntvct_el0; isb" : "=r"(value) :: "memory");
	return value;
}

static inline long invalid_call(long number)
{
	register long a0 __asm__("x0") = -1;
	register long a1 __asm__("x1") = 0;
	register long a2 __asm__("x2") = number == 48 ? -1 : 0;
	register long a3 __asm__("x3") = 0;
	register long a4 __asm__("x4") = -1;
	register long nr __asm__("x8") = number;
	__asm__ volatile("svc 0" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a3), "r"(a4), "r"(nr) : "memory", "cc");
	return a0;
}

static int compare(const void *a, const void *b)
{
	uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
	return (x > y) - (x < y);
}

int main(void)
{
	uint64_t a[10000], b[10000], start;
	unsigned anomalies = 0, errors_a = 0, errors_b = 0;
	cpu_set_t allowed, chosen;
	int cpu = -1;
	if (!sched_getaffinity(0, sizeof(allowed), &allowed)) {
		for (int i = 0; i < CPU_SETSIZE; i++) if (CPU_ISSET(i, &allowed)) cpu = i;
		if (CPU_ISSET(6, &allowed)) cpu = 6;
		CPU_ZERO(&chosen); CPU_SET(cpu, &chosen);
		if (sched_setaffinity(0, sizeof(chosen), &chosen)) cpu = -1;
	}
	for (int i = 0; i < 10000; i++) {
		start = ticks(); long result = invalid_call(48); a[i] = ticks() - start;
		errors_a += result < 0;
	}
	for (int i = 0; i < 10000; i++) {
		start = ticks(); long result = invalid_call(54); b[i] = ticks() - start;
		errors_b += result < 0;
	}
	qsort(a, 10000, sizeof(*a), compare); qsort(b, 10000, sizeof(*b), compare);
	for (int i = 0; i < 10000; i++) anomalies += a[i] > b[i] + 1;
	printf("uid=%u cpu=%d anomalies=%u/10000 medians=%llu/%llu errors=%u/%u\n",
	       (unsigned)getuid(), cpu, anomalies, (unsigned long long)a[5000],
	       (unsigned long long)b[5000], errors_a, errors_b);
	return 0;
}
