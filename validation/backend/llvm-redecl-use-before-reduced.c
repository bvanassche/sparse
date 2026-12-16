/*
 * Accessing an extern global before a later reduced-alignment redeclaration in
 * the same TU must not emit an over-aligned load against the reduced global.
 */
typedef _Float128 __attribute__((aligned(4))) f128_a4;
extern _Float128 g;

_Float128 load_before(void)
{
	return g;
}

f128_a4 g = 0;

_Float128 load_after(void)
{
	return g;
}

/*
 * check-name: llvm-redecl-use-before-reduced
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g = global fp128 .*, align 4
 * check-output-pattern(2): load fp128, ptr @g, align 4
 * check-output-excludes: align 16
 */
