/*
 * Verify memoization and depth cap 256 in sym_contains_deferred_typeof() and
 * queue_deferred_typeof_checks():
 * - A 12-level function-pointer typedef DAG completes without exponential blowup.
 * - A >32-depth deferred typeof() typedef redeclaration stays deferred and does
 *   not prematurely access an unused static inline helper.
 * - A >32-depth invalid typeof(...) __attribute__((bitwise)) is diagnosed.
 */
static inline int h_unused(void)
{
	int *p = 1;
	return !p;
}

typedef void (*f0_t)(int);
typedef f0_t (*f1_t)(f0_t, f0_t);
typedef f1_t (*f2_t)(f1_t, f1_t);
typedef f2_t (*f3_t)(f2_t, f2_t);
typedef f3_t (*f4_t)(f3_t, f3_t);
typedef f4_t (*f5_t)(f4_t, f4_t);
typedef f5_t (*f6_t)(f5_t, f5_t);
typedef f6_t (*f7_t)(f6_t, f6_t);
typedef f7_t (*f8_t)(f7_t, f7_t);
typedef f8_t (*f9_t)(f8_t, f8_t);
typedef f9_t (*f10_t)(f9_t, f9_t);
typedef f10_t (*f11_t)(f10_t, f10_t);
typedef f11_t (*f12_t)(f11_t, f11_t);
typedef f11_t (*f12_t)(f11_t, f11_t);
f12_t dag_var;

typedef typeof(typeof(&h_unused)) t0;
typedef t0 *t1;
typedef t1 *t2;
typedef t2 *t3;
typedef t3 *t4;
typedef t4 *t5;
typedef t5 *t6;
typedef t6 *t7;
typedef t7 *t8;
typedef t8 *t9;
typedef t9 *t10;
typedef t10 *t11;
typedef t11 *t12;
typedef t12 *t13;
typedef t13 *t14;
typedef t14 *t15;
typedef t15 *t16;
typedef t16 *t17;
typedef t17 *t18;
typedef t18 *t19;
typedef t19 *t20;
typedef t20 *t21;
typedef t21 *t22;
typedef t22 *t23;
typedef t23 *t24;
typedef t24 *t25;
typedef t25 *t26;
typedef t26 *t27;
typedef t27 *t28;
typedef t28 *t29;
typedef t29 *t30;
typedef t30 *t31;
typedef t31 *t32;
typedef t32 *t33;
typedef t33 *t34;
typedef t34 *t35;
typedef t35 td_deep;
typedef t35 td_deep;

typedef typeof(typeof(1.0)) __attribute__((bitwise))
	* * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * bad_bw_deep;

/*
 * check-name: typeof-nested-deep-dag
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-nested-deep-dag.c:71:9: error: invalid modifier
 * check-error-end
 */
