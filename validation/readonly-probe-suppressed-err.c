extern char *side_effect(void);

int bos_const_ok(void)
{
	char buf[8];

	return __builtin_object_size(((0, 1) ? buf : side_effect()), 0);
}

int bos_probe_suppressed_err(void)
{
	char buf[8];

	/*
	 * (undef_err, 1) folds to 1 during the readonly probe in
	 * probe_cond_const(), but triggers a suppressed error;
	 * end_readonly_probe() must reject it so __builtin_object_size()
	 * does not falsely drop side_effect() and fold to 8.
	 */
	return __builtin_object_size(((undef_err, 1) ? buf : side_effect()), 0);
}

/*
 * check-name: readonly-probe-suppressed-err
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): ret\\.32.*\\$8$
 * check-output-pattern(1): ret\\.32.*\\$0xffffffff$
 * check-error-start
readonly-probe-suppressed-err.c:20:40: error: undefined identifier 'undef_err'
 * check-error-end
 */
