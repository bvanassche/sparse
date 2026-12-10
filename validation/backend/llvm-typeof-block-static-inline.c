/*
 * Block-scope typeof() and nested typeof() declarations of file-scope
 * static inline functions without explicit 'extern' must inline direct
 * calls and emit internal out-of-line definitions when their address is
 * taken, with no undefined external declarations.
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
 * check-name: llvm-typeof-block-static-inline
 * check-command: sparse-llvm-dis -Wno-decl -std=gnu11 $file
 *
 * check-output-ignore
 * check-output-excludes: declare i32 @f
 * check-output-excludes: call i32 @f
 * check-output-contains: define internal i32 @f3(i32
 * check-output-contains: define internal i32 @f4(i32
 * check-output-pattern(1): add i32 .*, 1$
 * check-output-pattern(1): add i32 .*, 2$
 * check-output-pattern(1): add i32 .*, 3$
 * check-output-pattern(1): add i32 .*, 4$
 */
