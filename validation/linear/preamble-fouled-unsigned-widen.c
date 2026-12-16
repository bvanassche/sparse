/*
 * Collapsing a widened lazy SYM_FOULED into a SYM_NODE must clear stale
 * MOD_SIGNED so unsigned int enums zero-extend rather than sign-extend.
 */
enum __attribute__((aligned(16))) G : unsigned char;
enum __attribute__((bitwise, aligned(16))) E : unsigned int;

bw_t b1;

unsigned long long widen_bw(bw_t x)
{
	return (__force unsigned long long)x;
}

unsigned long long widen_ft(f_t x)
{
	return (__force unsigned long long)x;
}

unsigned long long widen_param(typeof(C1) x)
{
	return (__force unsigned long long)x;
}

unsigned long long widen_c1_direct(void)
{
	return (__force unsigned long long)C1;
}

/*
 * check-name: preamble-fouled-unsigned-widen
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include linear/preamble-fouled-unsigned-widen.inc linear/preamble-fouled-unsigned-widen-tu0.inc $file
 *
 * check-output-ignore
 * check-output-pattern(3): zext\.64
 * check-output-excludes: sext\.64
 */
