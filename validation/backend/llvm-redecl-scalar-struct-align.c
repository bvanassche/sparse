/*
 * Reduced-alignment typedef redeclarations of scalars and structs/unions must
 * lower both global alignment and memory access alignment consistently.
 */
typedef _Float128 __attribute__((aligned(4))) f128_4;
struct S {
	_Float128 x;
};
typedef struct S __attribute__((aligned(4))) S4;

extern f128_4 gx;
extern _Float128 gx;

extern _Float128 gx_rev;
extern f128_4 gx_rev;

extern S4 gs;
extern struct S gs;

_Float128 load_gx(void)
{
	return gx;
}

_Float128 load_gx_rev(void)
{
	return gx_rev;
}

_Float128 load_gs(void)
{
	return gs.x;
}

/*
 * check-name: llvm-redecl-scalar-struct-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @gx = external global fp128, align 4
 * check-output-contains: @gx_rev = external global fp128, align 4
 * check-output-contains: @gs = external global %struct\\.S, align 4
 * check-output-pattern(3): load fp128, ptr .*, align 4
 * check-output-excludes: align 16
 */
