struct __attribute__((capability("mutex"))) mutex { int x; };
static struct mutex mu;
void lock(struct mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct mutex *m) __attribute__((release_capability(m)));

/* Every enumerator refers to the previous one twice. */
enum {
	DAG_E0 = (void *)(0 + 0) != (void *)0,
	DAG_E1 = (void *)DAG_E0 != (void *)DAG_E0,
	DAG_E2 = (void *)DAG_E1 != (void *)DAG_E1,
	DAG_E3 = (void *)DAG_E2 != (void *)DAG_E2,
	DAG_E4 = (void *)DAG_E3 != (void *)DAG_E3,
	DAG_E5 = (void *)DAG_E4 != (void *)DAG_E4,
	DAG_E6 = (void *)DAG_E5 != (void *)DAG_E5,
	DAG_E7 = (void *)DAG_E6 != (void *)DAG_E6,
	DAG_E8 = (void *)DAG_E7 != (void *)DAG_E7,
	DAG_E9 = (void *)DAG_E8 != (void *)DAG_E8,
	DAG_E10 = (void *)DAG_E9 != (void *)DAG_E9,
	DAG_E11 = (void *)DAG_E10 != (void *)DAG_E10,
	DAG_E12 = (void *)DAG_E11 != (void *)DAG_E11,
	DAG_E13 = (void *)DAG_E12 != (void *)DAG_E12,
	DAG_E14 = (void *)DAG_E13 != (void *)DAG_E13,
	DAG_E15 = (void *)DAG_E14 != (void *)DAG_E14,
	DAG_E16 = (void *)DAG_E15 != (void *)DAG_E15,
	DAG_E17 = (void *)DAG_E16 != (void *)DAG_E16,
	DAG_E18 = (void *)DAG_E17 != (void *)DAG_E17,
	DAG_E19 = (void *)DAG_E18 != (void *)DAG_E18,
	DAG_E20 = (void *)DAG_E19 != (void *)DAG_E19,
	DAG_E21 = (void *)DAG_E20 != (void *)DAG_E20,
	DAG_E22 = (void *)DAG_E21 != (void *)DAG_E21,
	DAG_E23 = (void *)DAG_E22 != (void *)DAG_E22,
	DAG_E24 = (void *)DAG_E23 != (void *)DAG_E23,
};

static int dag_enum(void)
{
	return DAG_E24;
}

static void dag_enum_const(void)
{
	/* A constant, and a false one: lock() is not reachable. */
	if (DAG_E12)
		lock(&mu);
}

/* Two declarators per statement share each (nested) VLA type. */
#define DAG_T0(n) ({ typeof(int[n]) *a0, *b0; (void)a0; (void)b0; n; })
#define DAG_T1(n) ({ typeof(int[DAG_T0(n)]) *a1, *b1; (void)a1; (void)b1; n; })
#define DAG_T2(n) ({ typeof(int[DAG_T1(n)]) *a2, *b2; (void)a2; (void)b2; n; })
#define DAG_T3(n) ({ typeof(int[DAG_T2(n)]) *a3, *b3; (void)a3; (void)b3; n; })
#define DAG_T4(n) ({ typeof(int[DAG_T3(n)]) *a4, *b4; (void)a4; (void)b4; n; })
#define DAG_T5(n) ({ typeof(int[DAG_T4(n)]) *a5, *b5; (void)a5; (void)b5; n; })
#define DAG_T6(n) ({ typeof(int[DAG_T5(n)]) *a6, *b6; (void)a6; (void)b6; n; })
#define DAG_T7(n) ({ typeof(int[DAG_T6(n)]) *a7, *b7; (void)a7; (void)b7; n; })
#define DAG_T8(n) ({ typeof(int[DAG_T7(n)]) *a8, *b8; (void)a8; (void)b8; n; })
#define DAG_T9(n) ({ typeof(int[DAG_T8(n)]) *a9, *b9; (void)a9; (void)b9; n; })
#define DAG_T10(n) ({ typeof(int[DAG_T9(n)]) *a10, *b10; (void)a10; (void)b10; n; })
#define DAG_T11(n) ({ typeof(int[DAG_T10(n)]) *a11, *b11; (void)a11; (void)b11; n; })
#define DAG_T12(n) ({ typeof(int[DAG_T11(n)]) *a12, *b12; (void)a12; (void)b12; n; })
#define DAG_T13(n) ({ typeof(int[DAG_T12(n)]) *a13, *b13; (void)a13; (void)b13; n; })
#define DAG_T14(n) ({ typeof(int[DAG_T13(n)]) *a14, *b14; (void)a14; (void)b14; n; })
#define DAG_T15(n) ({ typeof(int[DAG_T14(n)]) *a15, *b15; (void)a15; (void)b15; n; })
#define DAG_T16(n) ({ typeof(int[DAG_T15(n)]) *a16, *b16; (void)a16; (void)b16; n; })
#define DAG_T17(n) ({ typeof(int[DAG_T16(n)]) *a17, *b17; (void)a17; (void)b17; n; })
#define DAG_T18(n) ({ typeof(int[DAG_T17(n)]) *a18, *b18; (void)a18; (void)b18; n; })
#define DAG_T19(n) ({ typeof(int[DAG_T18(n)]) *a19, *b19; (void)a19; (void)b19; n; })
#define DAG_T20(n) ({ typeof(int[DAG_T19(n)]) *a20, *b20; (void)a20; (void)b20; n; })
#define DAG_T21(n) ({ typeof(int[DAG_T20(n)]) *a21, *b21; (void)a21; (void)b21; n; })
#define DAG_T22(n) ({ typeof(int[DAG_T21(n)]) *a22, *b22; (void)a22; (void)b22; n; })
#define DAG_T23(n) ({ typeof(int[DAG_T22(n)]) *a23, *b23; (void)a23; (void)b23; n; })
#define DAG_T24(n) ({ typeof(int[DAG_T23(n)]) *a24, *b24; (void)a24; (void)b24; n; })

static void dag_vla(int n)
{
	(void)DAG_T24(n);
}

/*
 * check-name: thread-safety: shared subexpressions are not walked exponentially
 * check-command: sparse -Wno-decl -Wno-vla -Wthread-safety $file
 * check-timeout: 10
 */
