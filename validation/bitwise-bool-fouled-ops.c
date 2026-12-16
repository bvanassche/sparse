/*
 * Fouled bool-underlying bitwise types (~b, x | ~b, x ^ ~b, x ^ ~0) have
 * promoted upper 1-bits that make != 0 bool conversion always true, so
 * assigning, casting, or compound-assigning (|=, ^=) them back to a
 * bool-underlying bitwise type must warn rather than silently unfouling,
 * while x & ~b and x &= ~b remain clean.
 */
#define __bitwise __attribute__((bitwise))

typedef bool __bitwise bw_bool;
enum __bitwise eb_bw : bool { EBW0, EBW1 };

bw_bool ok_andnot_assign(bw_bool x, bw_bool b)
{
	x &= ~b;
	return x;
}

bw_bool ok_andnot(bw_bool x, bw_bool b)
{
	return x & ~b;
}

bw_bool ok_andnot0(bw_bool x)
{
	x &= ~0;
	return x;
}

bw_bool bad_xornot0_assign(bw_bool x)
{
	x ^= ~0;
	return x;
}

bw_bool bad_ornot_assign(bw_bool x, bw_bool b)
{
	x |= ~b;
	return x;
}

bw_bool bad_xornot_assign(bw_bool x, bw_bool b)
{
	x ^= ~b;
	return x;
}

bw_bool bad_ret_not(bw_bool b)
{
	return ~b;
}

bw_bool bad_cast_not(bw_bool b)
{
	return (bw_bool)~b;
}

enum eb_bw ok_enum_andnot_assign(enum eb_bw x, enum eb_bw b)
{
	x &= ~b;
	return x;
}

enum eb_bw ok_enum_andnot(enum eb_bw x, enum eb_bw b)
{
	return x & ~b;
}

enum eb_bw bad_enum_xornot0_assign(enum eb_bw x)
{
	x ^= ~0;
	return x;
}

enum eb_bw bad_enum_ret_not(enum eb_bw b)
{
	return ~b;
}

/*
 * check-name: bitwise-bool-fouled-ops
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-bool-fouled-ops.c:32:14: warning: restricted bw_bool degrades to integer
bitwise-bool-fouled-ops.c:38:14: warning: restricted bw_bool degrades to integer
bitwise-bool-fouled-ops.c:44:14: warning: restricted bw_bool degrades to integer
bitwise-bool-fouled-ops.c:50:16: warning: restricted bw_bool degrades to integer
bitwise-bool-fouled-ops.c:55:17: warning: restricted bw_bool degrades to integer
bitwise-bool-fouled-ops.c:71:14: warning: restricted eb_bw degrades to integer
bitwise-bool-fouled-ops.c:77:16: warning: restricted eb_bw degrades to integer
 * check-error-end
 */
