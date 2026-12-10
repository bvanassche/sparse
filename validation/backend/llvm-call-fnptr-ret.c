typedef int (*fp_t)(int);

static int inc(int x)
{
	return x + 1;
}

static int dbl(int x)
{
	return 2 * x;
}

static int (*get_inc(void))(int)
{
	return &inc;
}

static fp_t get_dbl(void)
{
	return dbl;
}

struct S {
	fp_t (*get)(void);
	int (*(*get2)(void))(int);
};

int foo(int x, struct S *s, fp_t (*ftbl[2])(void))
{
	return get_inc()(x) + get_dbl()(x) + s->get()(x) + s->get2()(x) +
	       ftbl[x & 1]()(x);
}

/*
 * check-name: llvm-call-fnptr-ret
 * check-description: Calling through a function pointer returned by a
 *	function call must not crash sparse-llvm.
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @foo(
 * check-output-pattern(5): call i32 %R[0-9]*\\.(i32 %ARG1\\.)
 * check-output-contains: call \\(i32 (i32)\\*\\|ptr\\) @get_inc()
 * check-output-contains: call \\(i32 (i32)\\*\\|ptr\\) @get_dbl()
 */
