/*
 * Verify that inline_function() forms the composite prototype before
 * cloning parameters and evaluating an inline body called through an
 * earlier prototyped declaration.
 */
static inline void fn_param(double (*cb)(double));

static double ok_cb(double x)
{
	return x + 1.0;
}

void call_fn_param(void)
{
	fn_param(ok_cb);
}

static inline void fn_param(double (*cb)())
{
	cb(1.0);
}

static inline double (*fn_ret(void))(double);

static double bad_ret(int x)
{
	return x;
}

int call_fn_ret(void)
{
	return fn_ret() != (void *)0;
}

static inline double (*fn_ret(void))()
{
	return bad_ret;
}

static double (*helper_ret(void))();

static inline double (*fn_typeof_ret(void))(double);

int call_fn_typeof_ret(void)
{
	return fn_typeof_ret() != (void *)0;
}

static inline __typeof__(helper_ret()) fn_typeof_ret(void)
{
	return bad_ret;
}

static inline double (*fn_rec_ret(int n))(double);

int call_fn_rec_ret(int n)
{
	return fn_rec_ret(n) != (void *)0;
}

static inline double (*fn_rec_ret(int n))()
{
	if (n > 0)
		return fn_rec_ret(n - 1);
	return ok_cb;
}

/* Re-entrant self-call in VLA parameter during inherit_composite_prototype(). */
static inline int fn_rec_vla_param(int (*cb)(int), int (*arr)[4]);
static inline int fn_rec_vla_param(int (*cb)(), int (*arr)[fn_rec_vla_param((void *)0, (void *)0)])
{
	return 4;
}

int call_fn_rec_vla_param(void)
{
	return fn_rec_vla_param((void *)0, (void *)0) +
	       fn_rec_vla_param((void *)0, (void *)0);
}

/* Composite copy returned by inherit_composite_prototype() must clear expanding. */
static inline int fn_twice_ret(int (*cb)(int));
static inline int fn_twice_ret(int (*cb)())
{
	(void)cb;
	return 7;
}

int call_fn_twice(void)
{
	return fn_twice_ret((void *)0) + fn_twice_ret((void *)0);
}

/* Composite copy during type_difference() must not leak expanding = 1. */
static inline int (*fn_ctx_vla(int n, char (*q)[1]))(int);
static inline int (*fn_ctx_vla(int n, char (*q)[1]))()
{
	__context__(1);
	return (int (*)(int))0;
}
static inline int (*fn_ctx_vla(int n, char (*q)[fn_ctx_vla(0, (void *)0) ? 1 : 2]))();

int call_fn_ctx_vla(void)
{
	int (*p)(int) = fn_ctx_vla(1, (void *)0);
	__context__(-1);
	return p != (void *)0;
}

static inline int (*fn_ctx_sizeof(int n, char (*q)[1]))(int);
static inline int (*fn_ctx_sizeof(int n, char (*q)[1]))()
{
	__context__(1);
	return (int (*)(int))0;
}
static inline int (*fn_ctx_sizeof(int n, char (*q)[sizeof(fn_ctx_sizeof(0, (void *)0))]))();

int call_fn_ctx_sizeof(void)
{
	int (*p)(int) = fn_ctx_sizeof(1, (void *)0);
	__context__(-1);
	return p != (void *)0;
}

/*
 * check-name: unprototyped-fn-inline-composite
 * check-command: sparse -std=gnu11 -Wcontext -Wno-decl -Wno-vla $file
 *
 * check-error-start
unprototyped-fn-inline-composite.c:37:16: warning: incorrect type in return expression (incompatible argument 1 (different base types))
unprototyped-fn-inline-composite.c:37:16:    expected double ( * )( ... )
unprototyped-fn-inline-composite.c:37:16:    got double ( * )( ... )
unprototyped-fn-inline-composite.c:51:16: warning: incorrect type in return expression (incompatible argument 1 (different base types))
unprototyped-fn-inline-composite.c:51:16:    expected double ( * )( ... )
unprototyped-fn-inline-composite.c:51:16:    got double ( * )( ... )
 * check-error-end
 */
