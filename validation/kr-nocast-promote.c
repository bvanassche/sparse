/*
 * Promoting K&R float parameters to double during argument checking must
 * preserve MOD_NOCAST so mismatched argument types still emit -Wnocast.
 */
typedef float __attribute__((nocast)) ncf;

int fn_ncf(x)
	ncf x;
{
	return 0;
}

void test_calls(float f, long double ld)
{
	fn_ncf(f);
	fn_ncf(ld);
}

/*
 * check-name: kr-nocast-promote
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-nocast-promote.c:15:16: warning: implicit cast to nocast type
kr-nocast-promote.c:16:16: warning: implicit cast to nocast type
 * check-error-end
 */
