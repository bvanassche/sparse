/*
 * Promoting K&R float and typeof-wrapped narrow integer parameters during
 * argument checking must preserve MOD_NOCAST so mismatched argument types
 * still emit -Wnocast.
 */
typedef short __attribute__((nocast)) nc16;
typedef float __attribute__((nocast)) ncf;

int fn_nc16(x)
	nc16 x;
{
	return 0;
}

int fn_tnc16(x)
	typeof((nc16)0) x;
{
	return 0;
}

int fn_ncf(x)
	ncf x;
{
	return 0;
}

void test_calls(long l, short s, float f, long double ld)
{
	fn_nc16(s);
	fn_nc16(l);
	fn_tnc16(s);
	fn_tnc16(l);
	fn_ncf(f);
	fn_ncf(ld);
}

/*
 * check-name: kr-nocast-promote
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-nocast-promote.c:29:17: warning: implicit cast to nocast type
kr-nocast-promote.c:30:17: warning: implicit cast to nocast type
kr-nocast-promote.c:31:18: warning: implicit cast to nocast type
kr-nocast-promote.c:32:18: warning: implicit cast to nocast type
kr-nocast-promote.c:33:16: warning: implicit cast to nocast type
kr-nocast-promote.c:34:16: warning: implicit cast to nocast type
 * check-error-end
 */
