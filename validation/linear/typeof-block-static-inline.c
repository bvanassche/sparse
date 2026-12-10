/*
 * Block-scope typeof() and nested typeof() declarations of file-scope
 * static inline functions without explicit 'extern' must inline direct
 * calls and emit out-of-line definitions when their address is taken.
 */
static inline int proto(int x)
{
	return x;
}

static inline int f1(int x)
{
	return x + 1;
}

static inline int f2(int x)
{
	return x + 2;
}

static inline int f3(int x)
{
	return x + 3;
}

static inline int f4(int x)
{
	return x + 4;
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

int (*addr3(void))(int)
{
	typeof(proto) f3;
	return f3;
}

int (*addr4(void))(int)
{
	typeof(typeof(proto)) f4;
	return f4;
}

/*
 * check-name: linear-typeof-block-static-inline
 * check-command: test-linearize -Wno-decl -std=gnu11 $file
 *
 * check-output-ignore
 * check-output-excludes: call\\.32 .* f1
 * check-output-excludes: call\\.32 .* f2
 * check-output-pattern(1): ^f3:$
 * check-output-pattern(1): ^f4:$
 * check-output-contains: add\\.32 .* %arg1, \\$1
 * check-output-contains: add\\.32 .* %arg1, \\$2
 * check-output-contains: add\\.32 .* %arg1, \\$3
 * check-output-contains: add\\.32 .* %arg1, \\$4
 */
