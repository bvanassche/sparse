/*
 * Preamble static objects initialized with the address of a TU static
 * inline function must emit those inline definitions out of line when
 * referenced, while unreferenced preamble objects do not.
 */
static inline int tu_hook(int x)
{
	return x + 10;
}

static inline int tu_hook2(int x)
{
	return x + 20;
}

static inline int tu_hook3(int x)
{
	return x + 30;
}

static inline int tu_unused(int x)
{
	return x + 40;
}

int call_tu1(int x)
{
	return pre_fp(x) + pre_call(x) + pre_arr[0](x) + cyc_a.other->fn(x);
}

/*
 * check-name: linear-preamble-static-obj-inline-callee
 * check-command: test-linearize -Wno-decl -include linear/preamble-static-obj-inline-callee.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^tu_hook:$
 * check-output-pattern(1): ^tu_hook2:$
 * check-output-pattern(1): ^tu_hook3:$
 * check-output-excludes: ^tu_unused:$
 * check-output-contains: add\\.32 .* %arg1, \\$10
 * check-output-contains: add\\.32 .* %arg1, \\$20
 * check-output-contains: add\\.32 .* %arg1, \\$30
 */
