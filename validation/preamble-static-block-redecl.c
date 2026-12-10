/*
 * References to preamble static objects and functions via block-scope or
 * file-scope extern redeclarations (both in a translation unit and inside
 * preamble static functions) must record and replay preamble accesses so TU
 * static inline callees are evaluated and diagnosed.
 */

static inline int tu_hook1(int x)
{
	int *p = 1;

	return x + *p;
}

static inline int tu_hook2(int x)
{
	int *p = 2;

	return x + *p;
}

static inline int tu_hook3(int x)
{
	int *p = 3;

	return x + *p;
}

static inline int tu_hook4(int x)
{
	int *p = 4;

	return x + *p;
}

static inline int tu_hook5(int x)
{
	int *p = 5;

	return x + *p;
}

extern int (*const pre_fp_file)(int);

int call_file_obj(int x)
{
	return pre_fp_file(x);
}

int call_block_obj(int x)
{
	extern int (*const pre_fp)(int);

	return pre_fp(x);
}

int call_block_fn(int x)
{
	extern int pre_direct(int);

	return pre_direct(x);
}

int call_inner(int x)
{
	return pre_fn_inner(x) + pre_fn_inner_obj(x);
}

/*
 * check-name: preamble-static-block-redecl
 * check-command: sparse -Wno-decl -include preamble-static-block-redecl.inc $file
 *
 * check-error-start
preamble-static-block-redecl.c:38:18: warning: incorrect type in initializer (different base types)
preamble-static-block-redecl.c:38:18:    expected int *p
preamble-static-block-redecl.c:38:18:    got int
preamble-static-block-redecl.c:10:18: warning: incorrect type in initializer (different base types)
preamble-static-block-redecl.c:10:18:    expected int *p
preamble-static-block-redecl.c:10:18:    got int
preamble-static-block-redecl.c:17:18: warning: incorrect type in initializer (different base types)
preamble-static-block-redecl.c:17:18:    expected int *p
preamble-static-block-redecl.c:17:18:    got int
preamble-static-block-redecl.c:31:18: warning: incorrect type in initializer (different base types)
preamble-static-block-redecl.c:31:18:    expected int *p
preamble-static-block-redecl.c:31:18:    got int
preamble-static-block-redecl.c:24:18: warning: incorrect type in initializer (different base types)
preamble-static-block-redecl.c:24:18:    expected int *p
preamble-static-block-redecl.c:24:18:    got int
 * check-error-end
 */
