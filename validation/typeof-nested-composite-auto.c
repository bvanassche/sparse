/*
 * The type of an __auto_type or C23 auto object initialized with a
 * parameter that inherits the composite prototype of a preceding
 * declaration (C11 6.2.7p3) is that composite type, also if the type of
 * the object is examined by a nested typeof() while the function body is
 * being parsed.
 */
void f(int (*cb)(int));
void f(int (*cb)())
{
	__auto_type a = cb;
	__auto_type b = a;
	auto d = cb;
	typeof(a) c1 = a;
	typeof(typeof(a)) c2 = a;
	typeof(typeof(b)) c3 = b;
	typeof(typeof(d)) c4 = d;
	typeof(typeof(*a)) *c5 = a;
	int (*bad)(double) = (typeof(typeof(a)))0;

	c1(1);
	c2(1);
	c3(1);
	c4(1);
	c5(1);
	a(1);
	b(1);
	d(1);
}

void g(int (*cb)(int));
void g(cb)
	int (*cb)();
{
	__auto_type a = cb;
	typeof(typeof(a)) c = a;

	c(1);
	a(1);
}

void deep_chain_and_dag(int (*cb)(int));
void deep_chain_and_dag(int (*cb)())
{
	__auto_type a0 = cb;
	__auto_type a1 = a0; __auto_type a2 = a1; __auto_type a3 = a2;
	__auto_type a4 = a3; __auto_type a5 = a4; __auto_type a6 = a5;
	__auto_type a7 = a6; __auto_type a8 = a7; __auto_type a9 = a8;
	__auto_type a10 = a9; __auto_type a11 = a10; __auto_type a12 = a11;
	__auto_type a13 = a12; __auto_type a14 = a13; __auto_type a15 = a14;
	__auto_type a16 = a15; __auto_type a17 = a16; __auto_type a18 = a17;
	__auto_type a19 = a18; __auto_type a20 = a19; __auto_type a21 = a20;
	__auto_type a22 = a21; __auto_type a23 = a22; __auto_type a24 = a23;
	__auto_type a25 = a24; __auto_type a26 = a25; __auto_type a27 = a26;
	__auto_type a28 = a27; __auto_type a29 = a28; __auto_type a30 = a29;
	__auto_type a31 = a30; __auto_type a32 = a31; __auto_type a33 = a32;
	__auto_type a34 = a33; __auto_type a35 = a34;
	typeof(typeof(a35)) c = a35;
	int (*bad_chain)(double) = (typeof(typeof(a35)))0;

	__auto_type d0 = cb;
	__auto_type d1 = 1 ? d0 : d0;
	__auto_type d2 = 1 ? d1 : d1;
	__auto_type d3 = 1 ? d2 : d2;
	__auto_type d4 = 1 ? d3 : d3;
	__auto_type d5 = 1 ? d4 : d4;
	__auto_type d6 = 1 ? d5 : d5;
	__auto_type d7 = 1 ? d6 : d6;
	__auto_type d8 = 1 ? d7 : d7;
	__auto_type d9 = 1 ? d8 : d8;
	__auto_type d10 = 1 ? d9 : d9;
	__auto_type d11 = 1 ? d10 : d10;
	__auto_type d12 = 1 ? d11 : d11;
	__auto_type d13 = 1 ? d12 : d12;
	__auto_type d14 = 1 ? d13 : d13;
	__auto_type d15 = 1 ? d14 : d14;
	__auto_type d16 = 1 ? d15 : d15;
	__auto_type d17 = 1 ? d16 : d16;
	__auto_type d18 = 1 ? d17 : d17;
	typeof(typeof(d18)) s = d18;

	c(1);
	s(1);
	(void)bad_chain;
}

/*
 * check-name: typeof-nested-composite-auto
 * check-command: sparse -std=gnu11 -Wno-decl $file
 * check-timeout: 5
 *
 * check-error-start
typeof-nested-composite-auto.c:33:9: warning: non-ANSI definition of function 'g'
typeof-nested-composite-auto.c:19:31: warning: incorrect type in initializer (incompatible argument 1 (different base types))
typeof-nested-composite-auto.c:19:31:    expected int ( *bad )( ... )
typeof-nested-composite-auto.c:19:31:    got int ( * )( ... )
typeof-nested-composite-auto.c:59:37: warning: incorrect type in initializer (incompatible argument 1 (different base types))
typeof-nested-composite-auto.c:59:37:    expected int ( *bad_chain )( ... )
typeof-nested-composite-auto.c:59:37:    got int ( * )( ... )
 * check-error-end
 */
