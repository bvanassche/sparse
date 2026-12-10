/*
 * Recursive static inline functions with VLA bounds (called, uninlined via
 * address-of, mutually recursive, or in parameter types) must not infinitely
 * re-enter inline_function() during evaluate_statement() / examine_fn_arguments().
 * Non-recursive inline helpers used in VLA bounds and nested inline argument
 * calls must still fold normally.
 */
static inline int f_vla(int n)
{
	if (n <= 0)
		return 1;
	char a[f_vla(n - 1)];
	return (int)sizeof(a);
}

int (*fp_vla)(int) = f_vla;

int call_vla(int n)
{
	return f_vla(n);
}

static inline int m2(int n);
static inline int m1(int n)
{
	if (n <= 0)
		return 1;
	char a[m2(n - 1)];
	return (int)sizeof(a);
}

static inline int m2(int n)
{
	if (n <= 0)
		return 1;
	char a[m1(n - 1)];
	return (int)sizeof(a);
}

int call_mutual(int n)
{
	return m1(n);
}

static inline int p_vla(int n, char (*p)[p_vla(n - 1, (void *)0)])
{
	if (n <= 0)
		return 1;
	return p ? 2 : 1;
}

int (*fp_pvla)(int, char (*)[1]) = (void *)p_vla;

/* Positive controls: non-recursive inline helper & nested inline args still fold. */
static inline int inc(int x)
{
	return x + 1;
}

int fold_helper_vla(void)
{
	char a[inc(4)];
	return (int)sizeof(a);
}

int fold_nested_arg(void)
{
	return inc(inc(4));
}

/* Forward-declared recursive inline with VLA parameter (type_difference). */
extern int gn;
static inline int p1(int n, char (*p)[1]);
static inline int p1(int n, char (*p)[p1(gn, (void *)0)])
{
	return n <= 0 ? 1 : (p ? 2 : 1);
}

int (*fp_p1)(int, char (*)[1]) = p1;

int call_p1(int n)
{
	return p1(n, (void *)0);
}

/* Recursive typeof return types (examine_symbol_type SYM_FN guard). */
static inline int tr_ok(int n);
static inline __typeof__(sizeof(char[tr_ok(1)]) ? 1 : 2) tr_ok(int n)
{
	return n + 1;
}

int call_tr_ok(int n)
{
	return tr_ok(n);
}

static inline int tr_rec(int n);
static inline __typeof__(sizeof(char[tr_rec(1)]) ? 1 : 2) tr_rec(int n)
{
	if (n <= 0)
		return 1;
	char a[tr_rec(n - 1)];
	return (int)sizeof(a);
}

int call_tr_rec(int n)
{
	return tr_rec(n);
}

/* Non-recursive inline helper in typeof return type still folds. */
static inline __typeof__(sizeof(char[inc(4)]) ? 1 : 2) tr_helper(int n)
{
	return n + (int)sizeof(char[inc(4)]);
}

int call_tr_helper(void)
{
	return tr_helper(10);
}

/*
 * check-name: inline-recursive-vla
 * check-command: test-linearize -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$5$
 * check-output-contains: ret\\.32 *\\$6$
 * check-output-contains: ret\\.32 *\\$15$
 */
