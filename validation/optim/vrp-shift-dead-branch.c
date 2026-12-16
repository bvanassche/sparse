struct pts_info {
	unsigned char level;
};

unsigned long long test_or_predicate_dead_shift(struct pts_info *pts,
						unsigned int oasz)
{
	unsigned int isz = pts->level * 9U + 12U;

	if (isz > oasz || oasz > 12U)
		return 0;
	if (oasz == 12U && 12U < isz)
		return 1;
	if (oasz == 12U && 12U == isz)
		return 0;
	if (oasz == 12U)
		return 1ULL << (12U - isz - 1U);
	return 1;
}

unsigned long long test_hoisted_field_eq0_dead_shift(struct pts_info *pts)
{
	unsigned int isz = pts->level * 9U + 12U;

	if (pts->level != 0)
		return 1;
	if (12U < isz)
		return 2;
	if (12U == isz)
		return 0;
	return 1ULL << (12U - isz - 1U);
}

int test_signed_affine_dead_shift(signed char x)
{
	int y;

	if (x < 0)
		return 0;
	y = x * 2 + 5;
	if (y < 5)
		return 1 << 40;
	if (y > 259)
		return 1 << 41;
	return y;
}

unsigned int test_u8_wrap_not_folded(unsigned char x)
{
	unsigned char b = x + 20U;

	if (b < 20U)
		return 1;
	return 0;
}

unsigned int test_u32_mul_wrap_not_folded(unsigned int x)
{
	unsigned int y;

	if (x > 0x20000000U)
		return 0;
	y = x * 9U;
	if (y < 10U)
		return 1;
	return 2;
}

unsigned int test_loop_phi_not_folded(unsigned int n)
{
	unsigned int i;
	unsigned int acc = 0;

	for (i = 0; i < n; i++) {
		if (i > 10U)
			acc += 1;
	}
	return acc;
}

/*
 * check-name: vrp dead shift branch elimination and wraparound safety
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: setne\.64
 * check-output-contains: setbe\.32 .*\$19$
 * check-output-contains: setbe\.32 .*\$9$
 * check-output-contains: seta\.32 .*\$10$
 * check-output-pattern(7): cbr[[:space:]]
 * check-output-excludes: shl\.
 * check-output-excludes: 4294967295
 */
