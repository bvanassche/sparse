/*
 * Prototyped C23 function redeclarations, pointer redeclarations, and array
 * redeclarations must preserve reduced alignment across composite merging and
 * array-to-pointer decay.
 */
typedef _Float128 __attribute__((aligned(4))) f128_4;
typedef _Float128 A4[4] __attribute__((aligned(4)));
typedef A4 Outer16[2] __attribute__((aligned(16)));

f128_4 *ret_fn(void);
_Float128 *ret_fn();

_Float128 *ret_fn2(void);
f128_4 *ret_fn2();

extern A4 g1;
extern _Float128 g1[4];

extern A4 g2[2];
extern _Float128 g2[2][4];

extern f128_4 *gp;
extern _Float128 *gp;

_Float128 use_redecl(void)
{
	return *ret_fn();
}

_Float128 use_redecl2(void)
{
	return *ret_fn2();
}

_Float128 use_g1_zero(void)
{
	return *g1;
}

_Float128 use_g1_idx(int i)
{
	return g1[i];
}

_Float128 use_g2_idx(int i)
{
	return g2[0][i];
}

_Float128 use_g2_deref(int i)
{
	auto row = *g2;
	return row[i];
}

_Float128 use_gp(void)
{
	return *gp;
}

_Float128 use_outer16(int c, _Float128 (*p1)[2][4], Outer16 *p2, int i, int j)
{
	return (*(c ? p1 : p2))[i][j];
}

/*
 * check-name: llvm-redecl-proto-array-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(8): load fp128, ptr .*, align 4
 * check-output-excludes: load fp128, ptr .*, align 16
 * check-output-excludes: @g[12] = .*, align 16
 */
