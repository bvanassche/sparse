struct Bad {
	int z;
};

void f(void)
{
	struct Bad *p = (void *)0;
	typeof(int [p->missing]) *a = 0;
	typeof(((struct {
		int x;
		typeof(1.0) __attribute__((bitwise)) b;
	} *)0)->x) *c = 0;
	typedef unsigned short __attribute__((bitwise)) be16;
	be16 x = 0;
	unsigned int plain = 0;

	plain = ~x;
	(void)a;
	(void)c;
	(void)plain;
}

/*
 * check-name: typeof-probe-replay-error-once
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-probe-replay-error-once.c:8:22: error: no member 'missing' in struct Bad
typeof-probe-replay-error-once.c:8:22: error: bad constant expression type
typeof-probe-replay-error-once.c:11:54: error: invalid modifier
 * check-error-end
 */
