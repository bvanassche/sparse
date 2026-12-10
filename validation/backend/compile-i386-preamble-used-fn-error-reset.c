/*
 * emit_used_preamble_fns() runs during emit_unit_end() after
 * clean_up_symbols(). It must call start_symbol_expansion() before emitting
 * each referenced preamble static function so an expand error on the last
 * symbol of the translation unit does not suppress backend warnings for the
 * emitted preamble function.
 */

int call_pre(double x)
{
	return pre_fp_warn(x);
}

int bad_last(int x, int y)
{
	switch (x) {
	case y:
		return 1;
	}
	return 0;
}

/*
 * check-name: compile-i386-preamble-used-fn-error-reset
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-used-fn-error-reset.inc $file
 *
 * check-output-ignore
 * check-error-start
backend/compile-i386-preamble-used-fn-error-reset.c:17:14: error: Expected constant expression in case statement
backend/compile-i386-preamble-used-fn-error-reset.c: note: in included file (through builtin):
backend/compile-i386-preamble-used-fn-error-reset.inc:3:26: warning: floating point support is not implemented
 * check-error-end
 */
