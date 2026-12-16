signed _BitInt(5) get_s5(void);
int get_s32(void);
__int128 get_s128(void);
unsigned int *get_uptr(void);

unsigned long long bitint5_shift_hi(unsigned _BitInt(5) s)
{
	if (s >= 16uwb && s <= 20uwb) {
		unsigned long long r = 1ULL << s;

		if (r < (1ULL << 16))
			return 1ULL << 100;
		return r;
	}
	return 0;
}

unsigned long long sub_backward_narrow(unsigned int x)
{
	if (x >= 10U && x <= 50U) {
		unsigned int y = x - 10U;

		if (y <= 5U) {
			if (x > 15U)
				return 1ULL << 100;
			return y;
		}
	}
	return 0;
}

int bitint5_vrp_arg(unsigned _BitInt(5) z)
{
	unsigned _BitInt(5) u = get_s5();

	if (z == 0uwb)
		return u < z;
	return 0;
}

unsigned long long sibling_pop_trail(int x)
{
	int a = 0;

	if (x < 0)
		a = 1;
	else
		a = 2;

	/* Neither branch dominates here; x < 0 and x >= 0 must remain live. */
	if (x < 0)
		return (unsigned long long)a + 10ULL;
	if (x >= 0)
		return (unsigned long long)a + 20ULL;
	return 1ULL << 100;
}

unsigned long long u128_div_mod(unsigned __int128 x)
{
	if (x >= 100 && x <= 200) {
		unsigned __int128 q = x / 10;
		unsigned __int128 r = x % 10;

		if (q < 10 || q > 20 || r >= 10)
			return 1ULL << 100;
		return (unsigned long long)(q + r);
	}
	return 0;
}

unsigned long long neg_asr_not_neg(int x, unsigned int u)
{
	if (x >= -16 && x <= -8) {
		int s = x >> 2;
		int n = -x;

		if (s > -2 || s < -4 || n < 8 || n > 16)
			return 1ULL << 100;
	}
	if (u >= 10U && u <= 20U) {
		unsigned int b = ~u;

		if (b > ~10U || b < ~20U)
			return 1ULL << 100;
	}
	return 0;
}

unsigned long long mul_backward_and_impossible(unsigned int x)
{
	if (x <= 100U) {
		unsigned int y = x * 3U;

		if (y <= 15U) {
			if (x > 5U)
				return 1ULL << 100;
		}
		switch (y) {
		case 1U:
			/* Impossible arm: narrow_pseudo() returns false. */
			return 42;
		case 6U:
			if (x != 2U)
				return 1ULL << 100;
			return 2;
		}
	}
	return 0;
}

int dead_vrp_used_signed(unsigned int x, unsigned int z)
{
	unsigned int u = get_s32();

	if (x > 5U) {
		if (x < 3U && z == 0U)
			return u < z;
	}
	return 0;
}

int swapped_le_zero(unsigned int z)
{
	unsigned int u = get_s32();

	if (z == 0U)
		return z <= u;
	return 0;
}

int u128_used_signed(unsigned __int128 z)
{
	unsigned __int128 u = get_s128();

	if (z == 0)
		return u < z;
	return 0;
}

unsigned __int128 vrp_u128_shl_assign(unsigned __int128 x, unsigned long long s)
{
	if (s == 0x100000000ULL)
		x <<= s;
	x <<= -1LL;
	return x;
}

unsigned int vrp_u32_shl_assign(unsigned int x, long long s)
{
	if (s == 0x80000000LL)
		x <<= s;
	return x;
}

int vrp_checked_nonneg_zero_cmp(int s, unsigned int limit)
{
	if (s < 0)
		return -1;
	unsigned int u = s;

	if (limit == 0U)
		return u >= limit;
	return 0;
}

int vrp_uptr_zero_cmp(unsigned int *q)
{
	unsigned int *p = get_uptr();

	if (!q)
		return p < q;
	return 0;
}

/*
 * check-name: vrp-edge-cases
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: select\.64 .*\$22, \$11
 * check-output-excludes: shl\.64.*\$100
 *
 * check-error-start
optim/vrp-edge-cases.c:37:28: warning: unsigned value that used to be signed checked against zero?
optim/vrp-edge-cases.c:34:39: signed value source
optim/vrp-edge-cases.c:127:29: warning: unsigned value that used to be signed checked against zero?
optim/vrp-edge-cases.c:124:33: signed value source
optim/vrp-edge-cases.c:136:28: warning: unsigned value that used to be signed checked against zero?
optim/vrp-edge-cases.c:133:39: signed value source
optim/vrp-edge-cases.c:143:23: warning: shift too big (4294967296) for type unsigned __int128
optim/vrp-edge-cases.c:144:15: warning: shift count is negative (-1)
optim/vrp-edge-cases.c:151:23: warning: shift too big (32) for type unsigned int
 * check-error-end
 */
