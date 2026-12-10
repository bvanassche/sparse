/*
 * A preamble static inline function that calls a static function that is
 * only defined (as a static inline function) in the first translation unit
 * must be shown once for that translation unit and must not call an
 * undefined function.
 */
static inline int tu_hook(int x)
{
	return x + 10;
}

int call_eager(int x)
{
	return ((int (*)(int))hook_leaf)(x);
}

int same_leaf(void)
{
	return pre_get() == get_leaf();
}

/*
 * check-name: linear-inline-preamble-tu-callee
 * check-command: test-linearize -Wno-decl -include linear/inline-preamble-tu-callee.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^hook_leaf:$
 * check-output-contains: add\\.32 .*, \\$11
 * check-output-excludes: call\\.32 .* tu_hook
 */
