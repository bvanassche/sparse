/*
 * Explicit over-alignment on a redeclaration must not be clobbered by a prior
 * reduced-alignment typedef, and multiple reduced-alignment redeclarations
 * must select the maximum explicit alignment independent of declaration order.
 */
typedef _Float128 __attribute__((aligned(1))) f128_a1;
typedef _Float128 __attribute__((aligned(8))) f128_a8;
typedef _Float128 A4[4] __attribute__((aligned(4)));
typedef int __attribute__((aligned(32))) i32_a32;

extern f128_a1 g1;
_Alignas(32) _Float128 g1 = 0;
_Static_assert(_Alignof(g1) == 32, "g1 align 32");

extern f128_a1 g2;
__attribute__((aligned(32))) _Float128 g2 = 0;

extern A4 ga;
_Alignas(32) _Float128 ga[4] = { 0 };
_Static_assert(_Alignof(ga) == 32, "ga align 32");

extern f128_a1 g4a;
f128_a8 g4a = 0;

extern f128_a8 g4b;
f128_a1 g4b = 0;

extern i32_a32 gi;
_Alignas(64) int gi = 0;

_Float128 use_all(void)
{
	return g1 + g2 + ga[0] + g4a + g4b + gi;
}

/*
 * check-name: llvm-redecl-explicit-overalign
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g1 = global fp128 .*, align 32
 * check-output-contains: @g2 = global fp128 .*, align 32
 * check-output-contains: @ga = global \\[4 x fp128\\] zeroinitializer, align 32
 * check-output-contains: @g4a = global fp128 .*, align 8
 * check-output-contains: @g4b = global fp128 .*, align 8
 * check-output-contains: @gi = global i32 0, align 64
 */
