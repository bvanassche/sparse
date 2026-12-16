struct S;
typedef typeof(((struct S *)0)->x) t1;
typedef t1 __attribute__((bitwise)) t2;
struct S {
	int x;
};

void f(t2 a, int b)
{
	a = b;
	(void)a;
}

/*
 * check-name: typeof-typedef-chain-bitwise
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-typedef-chain-bitwise.c:10:11: warning: incorrect type in assignment (different base types)
typeof-typedef-chain-bitwise.c:10:11:    expected restricted t2 [usertype] a
typeof-typedef-chain-bitwise.c:10:11:    got int b
 * check-error-end
 */
