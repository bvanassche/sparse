/*
 * Memoize visited symbols in expr_needs_typeof_defer() and
 * type_needs_typeof_defer_rec() so DAGs of __auto_type, C23 auto, and
 * typeof(expr) declarations are traversed in linear time instead of
 * exponentially.
 */
int h(int a, int b, int c, int d);
void sink(int *p);

void gnu_autotype_dag(int p)
{
	__auto_type a0 = p; sink(&a0);
	__auto_type a1 = h(a0, a0, a0, a0); sink(&a1);
	__auto_type a2 = h(a1, a1, a1, a1); sink(&a2);
	__auto_type a3 = h(a2, a2, a2, a2); sink(&a3);
	__auto_type a4 = h(a3, a3, a3, a3); sink(&a4);
	__auto_type a5 = h(a4, a4, a4, a4); sink(&a5);
	__auto_type a6 = h(a5, a5, a5, a5); sink(&a6);
	__auto_type a7 = h(a6, a6, a6, a6); sink(&a7);
	__auto_type a8 = h(a7, a7, a7, a7); sink(&a8);
	__auto_type a9 = h(a8, a8, a8, a8); sink(&a9);
	__auto_type a10 = h(a9, a9, a9, a9); sink(&a10);
	__auto_type a11 = h(a10, a10, a10, a10); sink(&a11);
	__auto_type a12 = h(a11, a11, a11, a11); sink(&a12);
	__auto_type a13 = h(a12, a12, a12, a12); sink(&a13);
	__auto_type a14 = h(a13, a13, a13, a13); sink(&a14);
	__auto_type a15 = h(a14, a14, a14, a14); sink(&a15);
	__auto_type a16 = h(a15, a15, a15, a15); sink(&a16);
	__auto_type a17 = h(a16, a16, a16, a16); sink(&a17);
	__auto_type a18 = h(a17, a17, a17, a17); sink(&a18);
	typeof(typeof(a18)) x = a18;
	(void)x;
}

void c23_auto_dag(int p)
{
	auto b0 = p; sink(&b0);
	auto b1 = h(b0, b0, b0, b0); sink(&b1);
	auto b2 = h(b1, b1, b1, b1); sink(&b2);
	auto b3 = h(b2, b2, b2, b2); sink(&b3);
	auto b4 = h(b3, b3, b3, b3); sink(&b4);
	auto b5 = h(b4, b4, b4, b4); sink(&b5);
	auto b6 = h(b5, b5, b5, b5); sink(&b6);
	auto b7 = h(b6, b6, b6, b6); sink(&b7);
	auto b8 = h(b7, b7, b7, b7); sink(&b8);
	auto b9 = h(b8, b8, b8, b8); sink(&b9);
	auto b10 = h(b9, b9, b9, b9); sink(&b10);
	auto b11 = h(b10, b10, b10, b10); sink(&b11);
	auto b12 = h(b11, b11, b11, b11); sink(&b12);
	auto b13 = h(b12, b12, b12, b12); sink(&b13);
	auto b14 = h(b13, b13, b13, b13); sink(&b14);
	auto b15 = h(b14, b14, b14, b14); sink(&b15);
	auto b16 = h(b15, b15, b15, b15); sink(&b16);
	auto b17 = h(b16, b16, b16, b16); sink(&b17);
	auto b18 = h(b17, b17, b17, b17); sink(&b18);
	typeof(typeof(b18)) x = b18;
	(void)x;
}

void typeof_expr_dag(int p)
{
	typeof(p) t0;
	typeof(h(t0, t0, t0, t0)) t1;
	typeof(h(t1, t1, t1, t1)) t2;
	typeof(h(t2, t2, t2, t2)) t3;
	typeof(h(t3, t3, t3, t3)) t4;
	typeof(h(t4, t4, t4, t4)) t5;
	typeof(h(t5, t5, t5, t5)) t6;
	typeof(h(t6, t6, t6, t6)) t7;
	typeof(h(t7, t7, t7, t7)) t8;
	typeof(h(t8, t8, t8, t8)) t9;
	typeof(h(t9, t9, t9, t9)) t10;
	typeof(h(t10, t10, t10, t10)) t11;
	typeof(h(t11, t11, t11, t11)) t12;
	typeof(h(t12, t12, t12, t12)) t13;
	typeof(h(t13, t13, t13, t13)) t14;
	typeof(h(t14, t14, t14, t14)) t15;
	typeof(h(t15, t15, t15, t15)) t16;
	typeof(h(t16, t16, t16, t16)) t17;
	typeof(h(t17, t17, t17, t17)) t18;
	typeof(typeof(t18)) x = 0;
	(void)x;
}

/*
 * check-name: typeof-nested-auto-dag
 * check-command: sparse -std=gnu23 -Wno-decl $file
 * check-timeout: 5
 */
