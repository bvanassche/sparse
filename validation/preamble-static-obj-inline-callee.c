/*
 * Preamble static objects initialized with the address of a TU static
 * inline function (including through structs, arrays, tentative forward
 * declarations, mutual object cycles, and preamble static functions
 * calling through such objects) must replay their accessed_syms in each
 * translation unit that references them, without accessing unreferenced
 * preamble objects.
 */
static inline int tu_hook(int x)
{
	int *p = 1;
	return *p + x;
}

static inline int tu_hook2(int x)
{
	int *q = 2;
	return *q + x;
}

static inline int tu_hook3(int x)
{
	int *r = 3;
	return *r + x;
}

static inline int tu_unused(int x)
{
	int *u = 4;
	return *u + x;
}

int call_tu(int x)
{
	return pre_fp(x) + pre_call(x) + pre_arr[0](x) + cyc_a.other->fn(x);
}

/*
 * check-name: preamble-static-obj-inline-callee
 * check-command: sparse -Wno-decl -include preamble-static-obj-inline-callee.inc $file
 *
 * check-error-start
preamble-static-obj-inline-callee.c:11:18: warning: incorrect type in initializer (different base types)
preamble-static-obj-inline-callee.c:11:18:    expected int *p
preamble-static-obj-inline-callee.c:11:18:    got int
preamble-static-obj-inline-callee.c:17:18: warning: incorrect type in initializer (different base types)
preamble-static-obj-inline-callee.c:17:18:    expected int *q
preamble-static-obj-inline-callee.c:17:18:    got int
preamble-static-obj-inline-callee.c:23:18: warning: incorrect type in initializer (different base types)
preamble-static-obj-inline-callee.c:23:18:    expected int *r
preamble-static-obj-inline-callee.c:23:18:    got int
 * check-error-end
 */
