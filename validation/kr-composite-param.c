/*
 * Per C11 6.2.7p3, a K&R function definition preceded by a compatible
 * prototype forms the composite type for each parameter (including
 * nested function-pointer parameters) while preserving K&R float
 * parameter size inside the body.
 */
void kr_cb(double (*cb)(double));
void kr_cb(cb)
	double (*cb)();
{
	cb(1.0);
}

static double bad_cb(int x)
{
	return x;
}

static double good_cb(double x)
{
	return x;
}

void call_kr_cb(void)
{
	kr_cb(good_cb);
	kr_cb(bad_cb);
}

void kr_float_and_cb(double x, double (*cb)(double));
void kr_float_and_cb(x, cb)
	float x;
	double (*cb)();
{
	_Static_assert(sizeof(x) == sizeof(float), "K&R float keeps float size");
	cb(x);
}

void call_kr_float_and_cb(void)
{
	kr_float_and_cb(1.0, good_cb);
	kr_float_and_cb(1.0, bad_cb);
}

void kr_two_protos(double (*a)(double), double (*b)());
void kr_two_protos(double (*a)(), double (*b)(double));
void kr_two_protos(a, b)
	double (*a)();
	double (*b)();
{
	a(1.0);
	b(2.0);
}

void call_kr_two_protos(void)
{
	kr_two_protos(good_cb, bad_cb);
	kr_two_protos(bad_cb, good_cb);
}

/*
 * check-name: kr-composite-param
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
kr-composite-param.c:9:9: warning: non-ANSI definition of function 'kr_cb'
kr-composite-param.c:32:9: warning: non-ANSI definition of function 'kr_float_and_cb'
kr-composite-param.c:48:9: warning: non-ANSI definition of function 'kr_two_protos'
kr-composite-param.c:27:15: warning: incorrect type in argument 1 (incompatible argument 1 (different base types))
kr-composite-param.c:27:15:    expected double ( *cb )( ... )
kr-composite-param.c:27:15:    got double ( * )( ... )
kr-composite-param.c:42:30: warning: incorrect type in argument 2 (incompatible argument 1 (different base types))
kr-composite-param.c:42:30:    expected double ( *cb )( ... )
kr-composite-param.c:42:30:    got double ( * )( ... )
kr-composite-param.c:57:32: warning: incorrect type in argument 2 (incompatible argument 1 (different base types))
kr-composite-param.c:57:32:    expected double ( *b )( ... )
kr-composite-param.c:57:32:    got double ( * )( ... )
kr-composite-param.c:58:23: warning: incorrect type in argument 1 (incompatible argument 1 (different base types))
kr-composite-param.c:58:23:    expected double ( *a )( ... )
kr-composite-param.c:58:23:    got double ( * )( ... )
 * check-error-end
 */
