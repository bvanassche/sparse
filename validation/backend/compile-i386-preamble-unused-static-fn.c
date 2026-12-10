/*
 * Preamble static functions must only be emitted in translation units that
 * reference them (directly, indirectly via function pointers, or from
 * preamble functions/objects emitted for that translation unit). If a later
 * translation unit defines a callee as static inline and never references the
 * preamble static function, emitting the unused preamble function would
 * create an undefined reference to the unemitted static inline callee.
 */
static inline int tu_hook(void)
{
	return 20;
}
int call1(void);
int call2(void)
{
	return call1() + pre_ext() + pre_obj_fp();
}

/*
 * check-name: compile-i386-preamble-unused-static-fn
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-unused-static-fn.inc ./backend/compile-i386-preamble-unused-static-fn-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^tu_hook\\.1:$
 * check-output-excludes: tu_hook\\.2
 * check-output-pattern(1): ^pre_fn\\.1:$
 * check-output-excludes: ^pre_fn\\.2:
 * check-output-pattern(1): ^pre_indirect\\.1:$
 * check-output-excludes: ^pre_indirect\\.2:
 * check-output-pattern(1): ^pre_ext:$
 * check-output-pattern(1): ^pre_by_ext\\.1:$
 * check-output-excludes: ^pre_by_ext\\.2:
 * check-output-pattern(1): ^pre_by_obj\\.1:$
 * check-output-pattern(1): ^pre_by_obj\\.2:$
 */
