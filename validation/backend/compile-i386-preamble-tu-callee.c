/*
 * Non-inline preamble functions and preamble object initializers that
 * reference a translation unit static inline callee must still emit the
 * out-of-line copy of the callee when the translation unit itself does not.
 */
static inline int tu_fn_callee(int x)
{
	return x + 5;
}

static inline int tu_obj_callee(int x)
{
	return x + 7;
}

int call_pre(int x)
{
	return pre_fn(x) + pre_fp(x);
}

/*
 * check-name: compile-i386-preamble-tu-callee
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-tu-callee.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^tu_fn_callee:$
 * check-output-pattern(1): ^tu_obj_callee:$
 * check-output-pattern(1): ^pre_fn:$
 * check-output-pattern(1): ^pre_fp:$
 */
