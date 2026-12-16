#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned short __bitwise be16;
typedef unsigned char __bitwise be8;

static void test(int c, be16 a16, be16 b16, be8 a8)
{
	/* Assigning back or masking unfouls cleanly */
	be16 u1 = a16 ^ ~0;
	be16 u2 = a16 | ~0;
	be16 u3 = c ? a16 : ~0;
	be16 u4 = a16 & ~0;
	be16 u5 = a16 ^ 0xffff;
	be16 u6 = c ? a16 : 0;

	/* C integer-promoted width & value semantics match ~a16 */
	_Static_assert(((__force be16)0xffff ^ ~0) != 0, "xor promotes");
	_Static_assert((__force int)((__force be16)0xffff ^ ~0) == (int)0xffff0000, "xor 32-bit");
	_Static_assert(((__force be16)0 | ~0) == -1, "or promotes");
	_Static_assert((__force int)((__force be8)0xff ^ -1) == (int)0xffffff00, "be8 xor");
	_Static_assert((__force int)(1 ? (__force be16)0xffff : ~0) == 0xffff, "cond true");
	_Static_assert((0 ? (__force be16)0xffff : ~0) == -1, "cond false");
	_Static_assert(sizeof(a16 ^ ~0) == sizeof(int), "sizeof xor");
	_Static_assert(sizeof(a16 | ~0) == sizeof(int), "sizeof or");

	/* Degrading uses of fouled results must warn under -Wbitwise */
	_Bool bool_xor = (a16 ^ ~0);
	_Bool bool_or = (a16 | ~0);
	_Bool bool_cond = (c ? a16 : ~0);
	int ord_xor = ((a16 ^ ~0) < 0);
	int ord_or = ((a16 | ~0) < 0);
	int ord_cond = ((c ? a16 : ~0) < 0);
	int cmp_xor = ((a16 ^ ~0) == (b16 ^ ~0));
	int cmp_or = ((a16 | ~0) == b16);
	int cmp_8 = ((a8 ^ -1) < 0);
	be16 wider_u = a16 ^ ~0U;
	be16 wider_ll = a16 | -1LL;
	be16 narrow_s = a16 | (short)-1;
	be8 narrow_c = a8 ^ (signed char)-1;
	int cmp_narrow = ((a16 | (short)-1) == a16);
	be16 foul_u = (~a16) | ~0U;
	be16 foul_ll = (~a16) ^ -1LL;
	int cmp_foul_u = (((~a16) | ~0U) == a16);
	int cmp_foul_ll = (((~a16) & -1LL) == a16);

	(void)u1; (void)u2; (void)u3; (void)u4; (void)u5; (void)u6;
	(void)bool_xor; (void)bool_or; (void)bool_cond;
	(void)ord_xor; (void)ord_or; (void)ord_cond;
	(void)cmp_xor; (void)cmp_or; (void)cmp_8;
	(void)wider_u; (void)wider_ll;
	(void)narrow_s; (void)narrow_c; (void)cmp_narrow;
	(void)foul_u; (void)foul_ll; (void)cmp_foul_u; (void)cmp_foul_ll;
}

/*
 * check-name: bitwise-narrow-all-ones
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-narrow-all-ones.c:27:31: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:28:30: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:29:30: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:30:29: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:31:28: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:32:28: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:33:29: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:33:43: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:34:28: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:34:37: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:35:26: warning: restricted be8 degrades to integer
bitwise-narrow-all-ones.c:36:24: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:36:28: warning: incorrect type in initializer (different base types)
bitwise-narrow-all-ones.c:36:28:    expected restricted be16 [usertype] wider_u
bitwise-narrow-all-ones.c:36:28:    got unsigned int
bitwise-narrow-all-ones.c:37:25: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:37:29: warning: incorrect type in initializer (different base types)
bitwise-narrow-all-ones.c:37:29:    expected restricted be16 [usertype] wider_ll
bitwise-narrow-all-ones.c:37:29:    got long long
bitwise-narrow-all-ones.c:40:32: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:40:48: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:41:24: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:41:30: warning: incorrect type in initializer (different base types)
bitwise-narrow-all-ones.c:41:30:    expected restricted be16 [usertype] foul_u
bitwise-narrow-all-ones.c:41:30:    got unsigned int
bitwise-narrow-all-ones.c:42:25: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:42:31: warning: incorrect type in initializer (different base types)
bitwise-narrow-all-ones.c:42:31:    expected restricted be16 [usertype] foul_ll
bitwise-narrow-all-ones.c:42:31:    got long long
bitwise-narrow-all-ones.c:43:29: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:43:45: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:44:30: warning: restricted be16 degrades to integer
bitwise-narrow-all-ones.c:44:47: warning: restricted be16 degrades to integer
 * check-error-end
 */
