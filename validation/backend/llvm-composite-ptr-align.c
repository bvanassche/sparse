/*
 * Redeclared prototypes must preserve reduced pointee alignment regardless
 * of declaration order.
 */
typedef _Float128 __attribute__((aligned(4))) f128_4;

f128_4 *ret_fn(void);
_Float128 *ret_fn();

_Float128 *ret_fn2(void);
f128_4 *ret_fn2();

_Float128 use_redecl(void)
{
	return *ret_fn();
}

_Float128 use_redecl2(void)
{
	return *ret_fn2();
}

/*
 * check-name: llvm-composite-ptr-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu17 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): load fp128, ptr .*, align 4
 * check-output-excludes: align 16
 */
