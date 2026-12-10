/*
 * Parsing a nested function inside a statement expression in a -include
 * preamble must save and restore function_scope alongside current_fn so
 * __func__ is not leaked into subsequent translation units.
 */
static int tu2_much_longer_name(void)
{
	_Static_assert(sizeof(__func__) == 21, "tu2_much_longer_name");
	return pre_outer_one();
}

/*
 * check-name: nested-fn-func-tu
 * check-command: sparse -include nested-fn-func-tu.inc $file
 */
