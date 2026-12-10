/*
 * apply_modifiers() must not wrap SYM_FN in SYM_TYPEOF when ctx->type_accessed_syms
 * is non-empty after an earlier TU examined the typedef.
 */
T_mf_tu __attribute__((mode(QI))) bad_mode_fn(void)
{
	return 0;
}

int ok_after_mode_fn(void)
{
	return 1;
}

/*
 * check-name: typeof-nested-mode-fn-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./typeof-nested-mode-fn-tu.inc ./typeof-nested-mode-fn-tu-tu1.inc $file
 *
 * check-error-start
typeof-nested-mode-fn-tu.c:6:1: error: don't know how to apply mode to int ( ... )
 * check-error-end
 */
