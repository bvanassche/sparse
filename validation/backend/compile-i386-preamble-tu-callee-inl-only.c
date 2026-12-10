/*
 * Same as compile-i386-preamble-tu-callee.c, except the translation unit
 * defines only static inline functions (list == NULL from sparse()).
 */
static inline int tu_fn_callee(int x)
{
	return x + 5;
}

static inline int tu_obj_callee(int x)
{
	return x + 7;
}

/*
 * check-name: compile-i386-preamble-tu-callee-inl-only
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-tu-callee.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^tu_fn_callee:$
 * check-output-pattern(1): ^tu_obj_callee:$
 * check-output-pattern(1): ^pre_fn:$
 * check-output-pattern(1): ^pre_fp:$
 */
