/*
 * Integer-only compound assignment operators (%=, &=, |=, ^=, <<=, >>=) must
 * reject floating-point right-hand operands.
 */
void f(int x, unsigned _BitInt(32) bx, float fl, double d, long double ld)
{
	x %= d;
	x &= d;
	x |= d;
	x ^= d;
	x <<= d;
	x >>= 1.5;
	x <<= ld;
	bx <<= fl;
}

/*
 * check-name: compound-assign-float-rhs
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
compound-assign-float-rhs.c:7:11: error: invalid assignment
compound-assign-float-rhs.c:8:11: error: invalid assignment
compound-assign-float-rhs.c:9:11: error: invalid assignment
compound-assign-float-rhs.c:10:11: error: invalid assignment
compound-assign-float-rhs.c:11:11: error: invalid assignment
compound-assign-float-rhs.c:12:11: error: invalid assignment
compound-assign-float-rhs.c:13:11: error: invalid assignment
compound-assign-float-rhs.c:14:12: error: invalid assignment
 * check-error-end
 */
