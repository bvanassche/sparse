/* SPDX-License-Identifier: MIT */
/*
 * Helper functions for manipulation & testing of integer values
 * like zero or sign-extensions.
 *
 * Copyright (C) 2017 Luc Van Oostenryck
 *
 */

#ifndef BITS_H
#define BITS_H

#include <assert.h>
#include <stdbool.h>

static inline unsigned long long sign_bit(unsigned size)
{
	assert(size <= 64);
	if (!size || size > 64)
		return 0;
	return 1ULL << (size - 1);
}

static inline unsigned long long sign_mask(unsigned size)
{
	unsigned long long sbit = sign_bit(size);
	return sbit ? sbit - 1 : 0;
}

static inline unsigned long long bits_mask(unsigned size)
{
	unsigned long long sbit = sign_bit(size);
	return sbit | (sbit ? sbit - 1 : 0);
}

static inline unsigned long long sign_bit_hi(unsigned size)
{
	return size > 64 ? sign_bit(size - 64) : 0ULL;
}

static inline unsigned long long sign_mask_hi(unsigned size)
{
	return size > 64 ? sign_mask(size - 64) : 0ULL;
}

static inline unsigned long long bits_mask_lo(unsigned size)
{
	return size >= 64 ? ~0ULL : bits_mask(size);
}

static inline unsigned long long bits_mask_hi(unsigned size)
{
	return size > 64 ? bits_mask(size - 64) : 0ULL;
}


static inline long long zero_extend(long long val, unsigned size)
{
	return val & bits_mask(size);
}

static inline long long sign_extend(long long val, unsigned size)
{
	if (val & sign_bit(size))
		val |= ~sign_mask(size);
	return val;
}

///
// sign extend @val but only if exactly representable
static inline long long sign_extend_safe(long long val, unsigned size)
{
	unsigned long long mask = bits_mask(size);
	if (!(val & ~mask))
		val = sign_extend(val, size);
	return val;
}

static inline long long bits_extend(long long val, unsigned size, int is_signed)
{
	val = zero_extend(val, size);
	if (is_signed)
		val = sign_extend(val, size);
	return val;
}

static inline int is_power_of_2(unsigned long long val)
{
	return val && !(val & (val - 1));
}

///
// log base 2 of an exact power-of-2
static inline int log2_exact(unsigned long long val)
{
	return 8 * sizeof(val) - __builtin_clzll(val) - 1;
}

static inline int cmp_int_128(unsigned long long hi1, long long lo1,
			      unsigned long long hi2, long long lo2,
			      bool is_signed)
{
	if (hi1 != hi2) {
		if (is_signed)
			return (long long)hi1 < (long long)hi2 ? -1 : 1;
		return hi1 < hi2 ? -1 : 1;
	}
	if ((unsigned long long)lo1 == (unsigned long long)lo2)
		return 0;
	return (unsigned long long)lo1 < (unsigned long long)lo2 ? -1 : 1;
}

#endif
