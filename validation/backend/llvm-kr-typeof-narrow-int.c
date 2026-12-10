/*
 * Deferred-typeof narrow-integer K&R parameters must use promoted i32 ABI
 * types in sparse-llvm for both definitions and calls, converting _Bool via
 * comparison against zero rather than truncation.
 */
static inline short h(void)
{
	return 0;
}

int f_short(int x);

int call_before(void)
{
	return f_short(100000);
}

int f_short(x)
	typeof(typeof(h())) x;
{
	return x;
}

int call_after(void)
{
	return f_short(100000);
}

int f_bool(int x);

int f_bool(x)
	typeof((_Bool)0) x;
{
	return x;
}

int call_bool(void)
{
	return f_bool(2);
}

/*
 * check-name: llvm-kr-typeof-narrow-int
 * check-command: sparse-llvm-dis -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @f_short(i32
 * check-output-contains: call i32 @f_short(i32 100000)
 * check-output-contains: define i32 @f_bool(i32
 * check-output-contains: icmp ne i32
 * check-output-contains: call i32 @f_bool(i32 2)
 */
