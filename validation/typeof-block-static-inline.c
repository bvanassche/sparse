/*
 * Block-scope typeof() and nested typeof() declarations of a file-scope
 * static inline function without explicit 'extern' must inherit the
 * definition so calls are inlined and expand / -Wcontext diagnostics fire.
 */
static inline int proto(int x)
{
	return x;
}

static inline int f1(int x)
{
	__context__(1);
	return x << 40;
}

static inline int f2(int x)
{
	__context__(1);
	return x << 40;
}

int g1(int x)
{
	typeof(proto) f1;
	return f1(x);
}

int g2(int x)
{
	typeof(typeof(proto)) f2;
	return f2(x);
}

/*
 * check-name: typeof-block-static-inline
 * check-command: sparse -Wno-decl -std=gnu11 $file
 *
 * check-error-start
typeof-block-static-inline.c:14:21: warning: shift too big (40) for type int
typeof-block-static-inline.c:23:5: warning: context imbalance in 'g1' - wrong count at exit
typeof-block-static-inline.c:20:21: warning: shift too big (40) for type int
typeof-block-static-inline.c:29:5: warning: context imbalance in 'g2' - wrong count at exit
 * check-error-end
 */
