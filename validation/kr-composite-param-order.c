void f(cb)
	double (*cb)(double);
{
	cb(1.0);
}

void f(double (*cb)());

static double good_cb(double x)
{
	return x;
}

static double bad_cb(int x)
{
	return x;
}

void caller(void)
{
	f(good_cb);
	f(bad_cb);
}

/*
 * check-name: kr-composite-param-order
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
kr-composite-param-order.c:2:9: warning: non-ANSI definition of function 'f'
kr-composite-param-order.c:22:11: warning: incorrect type in argument 1 (incompatible argument 1 (different base types))
kr-composite-param-order.c:22:11:    expected double ( *cb )( ... )
kr-composite-param-order.c:22:11:    got double ( * )( ... )
 * check-error-end
 */
