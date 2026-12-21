/*
 * A later unprototyped C99 declaration must not clobber an earlier prototyped
 * LLVM function declaration in get_fn_value().
 */
int c1(void)
{
	extern int foo(int a, int b);
	return foo(1, 2);
}

void *get_foo(void)
{
	extern int foo();
	return (void *)foo;
}

/*
 * check-name: llvm-fn-proto-unproto-redecl
 * check-command: sparse-llvm-dis -std=gnu99 -Wno-decl $file
 * check-output-ignore
 * check-output-contains: declare i32 @foo(i32, i32)
 * check-output-excludes: declare i32 @foo()
 */
