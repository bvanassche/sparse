/* Regression tests for overloadable & pass_object_size fixes (round 4) */

enum es { ES_A = -1, ES_B = 1 };
enum eu { EU_A = 0, EU_B = 1 };
enum ef : short { EF_A = 1 };

/* 1. _Atomic on function-pointer parameters must not be stripped */
int f_at1(void (*p)(int)) __attribute__((overloadable));
double f_at1(_Bool b) __attribute__((overloadable));
int f_at2(void (*p)(void (*)(int))) __attribute__((overloadable));
double f_at2(_Bool b) __attribute__((overloadable));

/* 2. &(*fn) must preserve ov_resolved */
double deref_mix(const void *p __attribute__((pass_object_size(0))))
	__attribute__((overloadable));
int deref_mix(int x) __attribute__((overloadable));

/* 3. Multi-level compatible pointers & arrays of compatible types */
int f_ml_arr(int (**p)[]) __attribute__((overloadable));
double f_ml_arr(void *p) __attribute__((overloadable));
int f_ml_carr(const int (**p)[]) __attribute__((overloadable));
double f_ml_carr(void *p) __attribute__((overloadable));
int f_ml_pcarr(int (* const *p)[]) __attribute__((overloadable));
double f_ml_pcarr(const void *p) __attribute__((overloadable));
int f_ml_epp_v(int **p) __attribute__((overloadable));
double f_ml_epp_v(void *p) __attribute__((overloadable));
int f_ml_epp_b(int **p) __attribute__((overloadable));
double f_ml_epp_b(_Bool b) __attribute__((overloadable));
int f_ml_eppc_v(int * const *p) __attribute__((overloadable));
double f_ml_eppc_v(void *p) __attribute__((overloadable));
int f_ml_eppc_b(int * const *p) __attribute__((overloadable));
double f_ml_eppc_b(_Bool b) __attribute__((overloadable));
int f_ml_eppc_d(int * const *p) __attribute__((overloadable));
double f_ml_eppc_d(double **p) __attribute__((overloadable));
int f_ml_fpp_v(int (**p)()) __attribute__((overloadable));
double f_ml_fpp_v(void *p) __attribute__((overloadable));
int f_ml_fpp_b(int (**p)()) __attribute__((overloadable));
double f_ml_fpp_b(_Bool b) __attribute__((overloadable));
int f_ml_cfpp(int (* const *p)()) __attribute__((overloadable));
double f_ml_cfpp(const void *p) __attribute__((overloadable));
int f_ml_afpp(int (* const *p)()) __attribute__((overloadable));
double f_ml_afpp(void *p) __attribute__((overloadable));
int f_ml_eap(int (*p)[10]) __attribute__((overloadable));
double f_ml_eap(void *p) __attribute__((overloadable));
int f_ml_fap(int (*(*p)[10])()) __attribute__((overloadable));
double f_ml_fap(void *p) __attribute__((overloadable));
int f_ml_fneap(void (*p)(int (*)[10])) __attribute__((overloadable));
double f_ml_fneap(_Bool b) __attribute__((overloadable));
int f_ml_fnfap(void (*p)(int (*(*)[10])())) __attribute__((overloadable));
double f_ml_fnfap(_Bool b) __attribute__((overloadable));
int f_ml_cepp_v(const int **p) __attribute__((overloadable));
double f_ml_cepp_v(void *p) __attribute__((overloadable));
int f_ml_cepp_b(const int **p) __attribute__((overloadable));
double f_ml_cepp_b(_Bool b) __attribute__((overloadable));
int f_ml_epcc_v(const int * const *p) __attribute__((overloadable));
double f_ml_epcc_v(void *p) __attribute__((overloadable));
int f_ml_ceap_v(const int (*p)[10]) __attribute__((overloadable));
double f_ml_ceap_v(const void *p) __attribute__((overloadable));
int f_ml_ceap_b(const int (*p)[10]) __attribute__((overloadable));
double f_ml_ceap_b(_Bool b) __attribute__((overloadable));
int f_ml_ceap_d(const int (*p)[10]) __attribute__((overloadable));
double f_ml_ceap_d(const double (*p)[10]) __attribute__((overloadable));
int f_ml_ecpap(int * const (*p)[10]) __attribute__((overloadable));
double f_ml_ecpap(const void *p) __attribute__((overloadable));

/* 4. Qualified enum E * <-> qualified underlying int pointer */
int f_qec_v(const int *p) __attribute__((overloadable));
double f_qec_v(const void *p) __attribute__((overloadable));
int f_qec_b(const int *p) __attribute__((overloadable));
double f_qec_b(_Bool b) __attribute__((overloadable));
int f_qec_d(const int *p) __attribute__((overloadable));
double f_qec_d(const double *p) __attribute__((overloadable));
int f_qev_v(volatile int *p) __attribute__((overloadable));
double f_qev_v(volatile void *p) __attribute__((overloadable));
int f_qeu_v(const unsigned int *p) __attribute__((overloadable));
double f_qeu_v(const void *p) __attribute__((overloadable));
int f_qic_b(const enum es *p) __attribute__((overloadable));
double f_qic_b(_Bool b) __attribute__((overloadable));
int f_qef_v(const short *p) __attribute__((overloadable));
double f_qef_v(const void *p) __attribute__((overloadable));
int f_uef_v(short *p) __attribute__((overloadable));
double f_uef_v(void *p) __attribute__((overloadable));
int f_qefn(void (*p)(const int *)) __attribute__((overloadable));
double f_qefn(_Bool b) __attribute__((overloadable));
int f_qeparm(void (*p)(int)) __attribute__((overloadable));
double f_qeparm(_Bool b) __attribute__((overloadable));
int f_qeret(const int (*p)(void)) __attribute__((overloadable));
double f_qeret(_Bool b) __attribute__((overloadable));
int f_epcp(int * const *p) __attribute__((overloadable));
double f_epcp(const void *p) __attribute__((overloadable));
int f_aep( _Atomic int *p) __attribute__((overloadable));
double f_aep(void *p) __attribute__((overloadable));

/* 5. Valid _Atomic element/array-qualifier cases with pass_object_size */
void pos_arr_const_atomic(int a[const _Atomic 10] __attribute__((pass_object_size(0))))
{
	(void)a;
}
void pos_atomic_elem_arr(_Atomic int a[const 10] __attribute__((pass_object_size(0))))
{
	(void)a;
}
void pos_atomic_pointee(_Atomic int * const p __attribute__((pass_object_size(0))))
{
	(void)p;
}

/* 8. Nested function-pointer parameters with pass_object_size */
int np1(void (*fp)(const void * __attribute__((pass_object_size(0)))))
	__attribute__((overloadable))
{
	(void)fp;
	return 1;
}
double np1(void (*fp)(const void *)) __attribute__((overloadable))
{
	(void)fp;
	return 2.0;
}
double np2(void (*fp)(const void *)) __attribute__((overloadable));
int np2(void (*fp)(const void * __attribute__((pass_object_size(0)))))
	__attribute__((overloadable));
int np3(void (*fp)(const void * __attribute__((pass_object_size(0))), const void *))
	__attribute__((overloadable))
{
	(void)fp;
	return 1;
}
double np3(void (*fp)(const void *, const void * __attribute__((pass_object_size(0)))))
	__attribute__((overloadable))
{
	(void)fp;
	return 2.0;
}

static void test_all(void (*pa1)(_Atomic int),
		     void (*pa2)(void (*)(_Atomic int)),
		     int (**app)[10],
		     const int (**capp)[10],
		     int (* const *pcapp)[10],
		     enum es **epp,
		     const enum es **cepp,
		     int (**fpp)(int),
		     int (* const *cfpp)(int),
		     enum es (*eap)[10],
		     const enum es (*ceap)[10],
		     enum es * const (*ecpap)[10],
		     int (*(*fap)[10])(int),
		     void (*fneap)(enum es (*)[10]),
		     void (*fnfap)(int (*(*)[10])(int)),
		     const enum es *cesp,
		     volatile enum es *vesp,
		     const enum eu *ceup,
		     const int *cip,
		     const enum ef *cefp,
		     enum ef *efp,
		     void (*fqep)(const enum es *),
		     void (*fqeparm)(const enum es),
		     const enum es (*fqeret)(void),
		     enum es * const *epcp,
		     _Atomic enum es *aep,
		     void (*plain_fp)(const void *))
{
	double (*fp1)(const void *) = (double (*)(const void *))*deref_mix;
	double (*fp2)(const void *) = (double (*)(const void *))&(*deref_mix);
	double (*fp3)(const void *) = &(*deref_mix);
	(void)fp1;
	(void)fp2;
	(void)fp3;

	_Static_assert(_Generic(f_at1(pa1), int: 0, double: 1), "atomic fn param");
	_Static_assert(_Generic(f_at2(pa2), int: 0, double: 1), "nested atomic fn param");

	_Static_assert(_Generic(f_ml_arr(app), int: 1, double: 0), "int(**)[10]");
	_Static_assert(_Generic(f_ml_carr(capp), int: 1, double: 0), "const int(**)[10]");
	_Static_assert(_Generic(f_ml_pcarr(pcapp), int: 1, double: 0), "int(* const *)[10]");
	_Static_assert(_Generic(f_ml_epp_v(epp), int: 1, double: 0), "enum** vs void*");
	_Static_assert(_Generic(f_ml_epp_b(epp), int: 1, double: 0), "enum** vs _Bool");
	_Static_assert(_Generic(f_ml_eppc_v(epp), int: 0, double: 1), "enum** -> int* const* vs void*");
	_Static_assert(_Generic(f_ml_eppc_b(epp), int: 0, double: 1), "enum** -> int* const* vs _Bool");
	_Static_assert(_Generic(f_ml_eppc_d(epp), int: 1, double: 0), "enum** -> int* const* vs double**");
	_Static_assert(_Generic(f_ml_fpp_v(fpp), int: 1, double: 0), "fnptr** vs void*");
	_Static_assert(_Generic(f_ml_fpp_b(fpp), int: 1, double: 0), "fnptr** vs _Bool");
	_Static_assert(_Generic(f_ml_cfpp(cfpp), int: 1, double: 0), "fnptr* const* vs const void*");
	_Static_assert(_Generic(f_ml_afpp(fpp), int: 0, double: 1), "fnptr** -> fnptr* const* vs void*");
	_Static_assert(_Generic(f_ml_eap(eap), int: 1, double: 0), "enum(*)[10] vs void*");
	_Static_assert(_Generic(f_ml_fap(fap), int: 1, double: 0), "fnptr(*)[10] vs void*");
	_Static_assert(_Generic(f_ml_fneap(fneap), int: 1, double: 0), "fn(enum(*)[10])");
	_Static_assert(_Generic(f_ml_fnfap(fnfap), int: 1, double: 0), "fn(fnptr(*)[10])");
	_Static_assert(_Generic(f_ml_cepp_v(cepp), int: 0, double: 1), "const enum** vs void*");
	_Static_assert(_Generic(f_ml_cepp_b(cepp), int: 0, double: 1), "const enum** vs _Bool");
	_Static_assert(_Generic(f_ml_epcc_v(epp), int: 0, double: 1), "enum** -> const int* const*");
	_Static_assert(_Generic(f_ml_ceap_v(ceap), int: 0, double: 1), "const enum(*)[10] vs const void*");
	_Static_assert(_Generic(f_ml_ceap_b(ceap), int: 0, double: 1), "const enum(*)[10] vs _Bool");
	_Static_assert(_Generic(f_ml_ceap_d(ceap), int: 1, double: 0), "const enum(*)[10] vs const double(*)[10]");
	_Static_assert(_Generic(f_ml_ecpap(ecpap), int: 1, double: 0), "enum* const(*)[10] vs const void*");

	_Static_assert(_Generic(f_qec_v(cesp), int: 0, double: 1), "const enum* vs const void*");
	_Static_assert(_Generic(f_qec_b(cesp), int: 0, double: 1), "const enum* vs _Bool");
	_Static_assert(_Generic(f_qec_d(cesp), int: 1, double: 0), "const enum* vs const double*");
	_Static_assert(_Generic(f_qev_v(vesp), int: 0, double: 1), "volatile enum* vs volatile void*");
	_Static_assert(_Generic(f_qeu_v(ceup), int: 0, double: 1), "const uenum* vs const void*");
	_Static_assert(_Generic(f_qic_b(cip), int: 0, double: 1), "const int* -> const enum* vs _Bool");
	_Static_assert(_Generic(f_qef_v(cefp), int: 0, double: 1), "const fixed enum* vs const void*");
	_Static_assert(_Generic(f_uef_v(efp), int: 1, double: 0), "fixed enum* vs void*");
	_Static_assert(_Generic(f_qefn(fqep), int: 0, double: 1), "fn(const enum*)");
	_Static_assert(_Generic(f_qeparm(fqeparm), int: 1, double: 0), "fn(const enum)");
	_Static_assert(_Generic(f_qeret(fqeret), int: 0, double: 1), "const enum(*)(void)");
	_Static_assert(_Generic(f_epcp(epcp), int: 1, double: 0), "enum* const* vs const void*");
	_Static_assert(_Generic(f_aep(aep), int: 1, double: 0), "_Atomic enum* vs void*");

	_Static_assert(_Generic(np1(plain_fp), int: 0, double: 1), "nested fnptr pos");
	_Static_assert(_Generic(np2(plain_fp), int: 0, double: 1), "nested fnptr pos swapped");
}

/*
 * check-name: overloadable-review-regress4
 * check-command: sparse -std=gnu17 -Wno-decl $file
 *
 * check-error-start
overloadable-review-regress4.c:166:42: warning: incorrect type in initializer (incompatible argument 1 (different base types))
overloadable-review-regress4.c:166:42:    expected double ( *fp3 )( ... )
overloadable-review-regress4.c:166:42:    got int ( * )( ... )
 * check-error-end
 */
