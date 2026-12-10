/*
 * File-scope bitwise typedefs used inside static inline helpers must preserve
 * pointer identity across inlining (-Wbitwise), and MOD_BITWISE must not copy
 * typeof_resolved from an earlier TU's resolved typedef onto a new SYM_RESTRICT.
 */
typedef T32_bw_tu __attribute__((bitwise)) bw32_tu_t;

static inline void unused_bw_tu_fn(void)
{
	constexpr bw32_tu_t x;
	_Thread_local bw32_tu_t y;
}

/*
 * check-name: typeof-nested-bitwise-tu
 * check-command: sparse -std=gnu23 -Wno-decl -Wbitwise -include ./typeof-nested-bitwise-tu.inc ./typeof-nested-bitwise-tu-tu1.inc $file
 *
 * check-error-start
typeof-nested-bitwise-tu.c:10:29: error: constexpr variable 'x' without initializer
typeof-nested-bitwise-tu.c:11:33: error: thread-local variable 'y' at block scope must be 'static' or 'extern'
 * check-error-end
 */
