/*
 * Signed bitwise operands combined with wider positive or unsigned all-ones
 * constants (0xffff, 0xffffffffLL, 0xffffffffU) must degrade to integer
 * because their C value/signedness does not match -1 at the restricted width,
 * whereas -1 and ~0 remain allowed.
 */
#define __bitwise __attribute__((bitwise))
typedef short __bitwise sbe16;
typedef int __bitwise sbe32;

void test_signed_wide_all_ones(sbe16 a16, sbe32 a32)
{
	sbe16 ok1 = a16 | -1;
	sbe16 ok2 = a16 ^ ~0;
	sbe16 ok3 = a16 & -1;
	sbe32 ok4 = a32 | -1;
	sbe32 ok5 = a32 & ~0;

	sbe16 bad1 = a16 | 0xffff;
	sbe16 bad2 = a16 ^ 0xffff;
	sbe16 bad3 = a16 & 0xffff;
	sbe32 bad4 = a32 | 0xffffffffLL;
	sbe32 bad5 = a32 | 0xffffffffU;

	(void)ok1;
	(void)ok2;
	(void)ok3;
	(void)ok4;
	(void)ok5;
	(void)bad1;
	(void)bad2;
	(void)bad3;
	(void)bad4;
	(void)bad5;
}

/*
 * check-name: bitwise-signed-wide-all-ones
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-signed-wide-all-ones.c:19:22: warning: restricted sbe16 degrades to integer
bitwise-signed-wide-all-ones.c:19:26: warning: incorrect type in initializer (different base types)
bitwise-signed-wide-all-ones.c:19:26:    expected restricted sbe16 [usertype] bad1
bitwise-signed-wide-all-ones.c:19:26:    got int
bitwise-signed-wide-all-ones.c:20:22: warning: restricted sbe16 degrades to integer
bitwise-signed-wide-all-ones.c:20:26: warning: incorrect type in initializer (different base types)
bitwise-signed-wide-all-ones.c:20:26:    expected restricted sbe16 [usertype] bad2
bitwise-signed-wide-all-ones.c:20:26:    got int
bitwise-signed-wide-all-ones.c:21:22: warning: restricted sbe16 degrades to integer
bitwise-signed-wide-all-ones.c:21:26: warning: incorrect type in initializer (different base types)
bitwise-signed-wide-all-ones.c:21:26:    expected restricted sbe16 [usertype] bad3
bitwise-signed-wide-all-ones.c:21:26:    got int
bitwise-signed-wide-all-ones.c:22:22: warning: restricted sbe32 degrades to integer
bitwise-signed-wide-all-ones.c:22:26: warning: incorrect type in initializer (different base types)
bitwise-signed-wide-all-ones.c:22:26:    expected restricted sbe32 [usertype] bad4
bitwise-signed-wide-all-ones.c:22:26:    got long long
bitwise-signed-wide-all-ones.c:23:22: warning: restricted sbe32 degrades to integer
bitwise-signed-wide-all-ones.c:23:26: warning: incorrect type in initializer (different base types)
bitwise-signed-wide-all-ones.c:23:26:    expected restricted sbe32 [usertype] bad5
bitwise-signed-wide-all-ones.c:23:26:    got unsigned int
 * check-error-end
 */
