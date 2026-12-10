/*
 * Preamble static objects initialized with the address of a TU static
 * inline function must emit those inline definitions out of line in
 * compile --arch=i386.
 */
static inline int tu_hook(int x)
{
	return x + 10;
}

static inline int tu_hook2(int x)
{
	return x + 20;
}

int call_tu1(int x)
{
	return pre_fp(x) + pre_call(x) + pre_arr[0](x);
}

/*
 * check-name: compile-i386-preamble-static-obj-inline-callee
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-static-obj-inline-callee.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^tu_hook:$
 * check-output-pattern(1): ^tu_hook2:$
 * check-output-contains: ^[[:space:]]*\\.long[[:space:]]*tu_hook$
 * check-output-contains: ^[[:space:]]*\\.long[[:space:]]*tu_hook2$
 */
