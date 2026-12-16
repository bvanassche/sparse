/*
 * Composite function pointer return types and redeclared prototypes must
 * preserve reduced pointee alignment regardless of operand/declaration order.
 */
typedef _Float128 __attribute__((aligned(4))) f128_4;
typedef _Float128 A4[4] __attribute__((aligned(4)));

_Float128 cond_fn_lr(int c, _Float128 *(*fp1)(void), f128_4 *(*fp2)(void))
{
	return *(c ? fp1 : fp2)();
}

_Float128 cond_fn_rl(int c, _Float128 *(*fp1)(void), f128_4 *(*fp2)(void))
{
	return *(c ? fp2 : fp1)();
}

_Float128 cond_arr_lr(int c, _Float128 (*(*fp1)(void))[4], A4 *(*fp2)(void))
{
	return (*(c ? fp1 : fp2)())[0];
}

_Float128 cond_arr_rl(int c, _Float128 (*(*fp1)(void))[4], A4 *(*fp2)(void))
{
	return (*(c ? fp2 : fp1)())[0];
}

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
 * check-output-pattern(6): load fp128, ptr .*, align 4
 * check-output-excludes: align 16
 */
