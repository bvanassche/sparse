/*
 * Showing a deferred preamble static inline function that takes the address of
 * a translation-unit static inline function must drain late entries added to
 * translation_unit_used_list.
 */
static inline int tu_hook(int x)
{
	return x + 10;
}

int call_pre(int x)
{
	return pre_get()(x);
}

/*
 * check-name: linear-defer-preamble-late-used-list
 * check-command: test-linearize -Wno-decl -include linear/defer-preamble-late-used-list.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^hook_leaf:$
 * check-output-pattern(1): ^tu_hook:$
 */
