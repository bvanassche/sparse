/*
 * Conditional expressions with non-literal integer constant conditions
 * (sizeof, !, arithmetic) must evaluate the taken branch in both
 * cast_constant_value() and fouled_expr_from_unsigned_restrict() without
 * false-positive -Wbitwise warnings.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned short __bitwise be16;

void test_cond_ice(void)
{
	_Static_assert((1 ? (__force be16)0 : ~0) >= 0, "lit 1");
	_Static_assert((0 ? (__force be16)0 : ~0) < 0, "lit 0");
	_Static_assert((1 ? ~((__force be16)0) : (__force be16)0) < 0, "lit 1 fouled");

	_Static_assert(((sizeof(be16) == 2) ? (__force be16)0 : ~0) >= 0, "sizeof==2");
	_Static_assert(((sizeof(be16) == 4) ? (__force be16)0 : ~0) < 0, "sizeof==4");
	_Static_assert(((!0) ? (__force be16)0 : ~0) >= 0, "!0");
	_Static_assert(((!1) ? (__force be16)0 : ~0) < 0, "!1");
	_Static_assert(((1 + 1) ? (__force be16)0 : ~0) >= 0, "1+1");
	_Static_assert(((sizeof(be16) == 2) ? ~((__force be16)0) : (__force be16)0) < 0,
		       "sizeof==2 fouled");
	_Static_assert(((!0) ? ~((__force be16)0) : (__force be16)0) < 0, "!0 fouled");
}

/*
 * check-name: bitwise-fouled-cond-ice
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
