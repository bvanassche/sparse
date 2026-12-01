/* inherit_static() ignores superseded static void f() on unrelated overload */
struct __attribute__((capability("mutex"))) ov_mu {
	int x;
};

static void sup_f();
extern void sup_f(int);
void sup_f(double x) __attribute__((overloadable))
{
	(void)x;
}
void sup_f(struct ov_mu *m) __attribute__((overloadable))
	__attribute__((acquire_capability(m)));

static void test_superseded_ts(struct ov_mu *m)
{
	int sup_f = 0;
	(void)sup_f;
	{
		extern void sup_f(struct ov_mu *m) __attribute__((overloadable));
		sup_f(m);
	}
}

/*
 * check-name: overloadable-superseded-static-ts
 * check-command: sparse -std=c11 -Wdecl -Wthread-safety $file
 *
 * check-error-start
overloadable-superseded-static-ts.c:8:6: warning: symbol 'sup_f' was not declared. Should it be static?
overloadable-superseded-static-ts.c:23:1: warning: mutex 'm' is still held at the end of function
overloadable-superseded-static-ts.c:21:22: note: mutex acquired here
 * check-error-end
 */
