/*
 * A parameter of a function definition inherits the composite prototype
 * of a preceding declaration (C11 6.2.7p3). typeof(typeof(param)) must
 * see the same composite type as typeof(param), both for prototyped and
 * for K&R definitions.
 */
void f(int (*cb)(int));
void f(int (*cb)())
{
	typeof(cb) c1 = cb;
	typeof(typeof(cb)) c2 = cb;
	typeof(typeof(typeof(cb))) c3 = cb;
	typeof(typeof(*cb)) *c4 = cb;
	int (*bad1)(double) = (typeof(cb))0;
	int (*bad2)(double) = (typeof(typeof(cb)))0;

	c1(1);
	c2(1);
	c3(1);
	c4(1);
}

void g(int (*cb)(int));
void g(cb)
	int (*cb)();
{
	typeof(cb) c1 = cb;
	typeof(typeof(cb)) c2 = cb;
	int (*bad1)(double) = (typeof(cb))0;
	int (*bad2)(double) = (typeof(typeof(cb)))0;

	c1(1);
	c2(1);
}

/*
 * check-name: typeof-nested-composite-param
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
typeof-nested-composite-param.c:25:9: warning: non-ANSI definition of function 'g'
typeof-nested-composite-param.c:14:32: warning: incorrect type in initializer (incompatible argument 1 (different base types))
typeof-nested-composite-param.c:14:32:    expected int ( *bad1 )( ... )
typeof-nested-composite-param.c:14:32:    got int ( * )( ... )
typeof-nested-composite-param.c:15:32: warning: incorrect type in initializer (incompatible argument 1 (different base types))
typeof-nested-composite-param.c:15:32:    expected int ( *bad2 )( ... )
typeof-nested-composite-param.c:15:32:    got int ( * )( ... )
typeof-nested-composite-param.c:29:32: warning: incorrect type in initializer (incompatible argument 1 (different base types))
typeof-nested-composite-param.c:29:32:    expected int ( *bad1 )( ... )
typeof-nested-composite-param.c:29:32:    got int ( * )( ... )
typeof-nested-composite-param.c:30:32: warning: incorrect type in initializer (incompatible argument 1 (different base types))
typeof-nested-composite-param.c:30:32:    expected int ( *bad2 )( ... )
typeof-nested-composite-param.c:30:32:    got int ( * )( ... )
 * check-error-end
 */
