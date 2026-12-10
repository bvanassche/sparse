/*
 * Verify compile-i386 lowers compound assignments (+=, -=, *=, /=, %=, &=,
 * |=, ^=, <<=, >>=) for direct locals, indirect pointers, pointer arithmetic,
 * narrow/widening promotions, 64-bit integers, and _Bool targets.
 */

int cmpd_ops(int x)
{
	x += 10;
	x -= 3;
	x *= 4;
	x /= 2;
	x %= 9;
	x |= 0x20;
	x &= 0x3f;
	x ^= 0x05;
	x <<= 2;
	x >>= 1;
	return x;
}

int cmpd_indir(int *p, int d)
{
	*p += d;
	*p -= 1;
	return *p;
}

int *cmpd_ptr(int *p, int n)
{
	p += n;
	return p;
}

int cmpd_narrow_shr(signed char sc, unsigned char uc)
{
	sc >>= 1;
	uc >>= 1;
	return (int)sc + (int)uc;
}

int cmpd_widen(int x, long long d)
{
	x += d;
	return x;
}

long long cmpd_ll(long long x, long long y)
{
	x += y;
	x -= 5;
	return x;
}

_Bool cmpd_bool(_Bool b)
{
	b += 1;
	return b;
}

/*
 * check-name: compile-i386-compound-assign
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^cmpd_ops:
 * check-output-contains: ^cmpd_indir:
 * check-output-contains: ^cmpd_ptr:
 * check-output-contains: ^cmpd_narrow_shr:
 * check-output-contains: ^cmpd_widen:
 * check-output-contains: ^cmpd_ll:
 * check-output-contains: ^cmpd_bool:
 * check-output-contains: imull
 * check-output-contains: idivl
 * check-output-contains: shll
 * check-output-contains: sarl
 */
