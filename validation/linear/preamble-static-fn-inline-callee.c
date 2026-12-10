/*
 * A non-inline static function defined in the preamble that calls a static
 * function that the translation unit defines as a static inline function
 * must cause an out-of-line copy of that definition to be emitted.
 */
static inline int tu_hook(int x)
{
	return x + 10;
}
int call_tu1(int x)
{
	return pre_direct(x) + pre_inl(x);
}

/*
 * check-name: linear-preamble-static-fn-inline-callee
 * check-command: test-linearize -Wno-decl -include linear/preamble-static-fn-inline-callee.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^tu_hook:$
 * check-output-pattern(2): call\\.32 .* tu_hook, %arg1
 * check-output-contains: add\\.32 .* %arg1, \\$10
 */
