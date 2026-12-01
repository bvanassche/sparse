/* 1. (*f)(p) must not re-run overload resolution to pick pass_object_size */
double deref_f1(const void *p __attribute__((pass_object_size(0))))
	__attribute__((overloadable));
int deref_f1(const void *p) __attribute__((overloadable));
int deref_f2(const void *p) __attribute__((overloadable));
double deref_f2(const void *p __attribute__((pass_object_size(0))))
	__attribute__((overloadable));

double deref_mix(const void *p __attribute__((pass_object_size(0))))
	__attribute__((overloadable));
int deref_mix(int x) __attribute__((overloadable));

static void test_deref_pos(const void *p)
{
	_Static_assert(sizeof((*deref_f1)(p)) == sizeof(int), "(*deref_f1)(p)");
	_Static_assert(sizeof((*deref_f2)(p)) == sizeof(int), "(*deref_f2)(p)");
	_Static_assert(sizeof(_Generic(0, int: *deref_f1)(p)) == sizeof(int), "_Generic *deref_f1");
	(void)(*deref_mix)(p);
	(void)(**deref_mix)(p);
	double (*fp)(const void *) = *deref_mix;
	(void)fp;
}

/* 3. Compatible prototyped <-> unprototyped fnptr ranked as conversion */
int fn_rank(void (*)(int)) __attribute__((overloadable));
double fn_rank(void (*)()) __attribute__((overloadable));

int fn_tie(void (*)(), int *) __attribute__((overloadable));
double fn_tie(void (*)(int), const int *) __attribute__((overloadable));

static void test_fnptr_rank(void (*pi)(int), void (*pu)(), int *ip)
{
	_Static_assert(sizeof(fn_rank(pi)) == sizeof(int), "fn_rank(pi)");
	_Static_assert(sizeof(fn_rank(pu)) == sizeof(double), "fn_rank(pu)");
	(void)fn_tie(pi, ip);
}

/* 4. enum E * <-> underlying integer pointer ranked as conversion */
enum eu { EU_A = 0 };
enum es { ES_A = -1 };
int ep1(unsigned int *) __attribute__((overloadable));
double ep1(void *) __attribute__((overloadable));
int ep2(unsigned int *) __attribute__((overloadable));
double ep2(_Bool) __attribute__((overloadable));
int ep3(unsigned int *) __attribute__((overloadable));
double ep3(double *) __attribute__((overloadable));
int ep4(enum eu *) __attribute__((overloadable));
double ep4(void *) __attribute__((overloadable));
int ep5(int *) __attribute__((overloadable));
double ep5(void *) __attribute__((overloadable));

static void test_enum_ptr(enum eu *peu, enum es *pes, unsigned int *pu)
{
	_Static_assert(sizeof(ep1(peu)) == sizeof(int), "ep1");
	_Static_assert(sizeof(ep2(peu)) == sizeof(int), "ep2");
	_Static_assert(sizeof(ep3(peu)) == sizeof(int), "ep3");
	_Static_assert(sizeof(ep4(pu)) == sizeof(int), "ep4");
	_Static_assert(sizeof(ep5(pes)) == sizeof(int), "ep5");
}

/* 5. _BitInt(8) vs void (*)() and compatible prototyped fnptr params */
int bi_fn(void (*)()) __attribute__((overloadable));
double bi_fn(_Bool) __attribute__((overloadable));
int arr_fn(void (*)(int (*)[])) __attribute__((overloadable));
double arr_fn(_Bool) __attribute__((overloadable));

static void test_compat_fnptr(void (*pb)(_BitInt(8)), void (*pa)(int (*)[4]))
{
	_Static_assert(sizeof(bi_fn(pb)) == sizeof(int), "bi_fn");
	_Static_assert(sizeof(arr_fn(pa)) == sizeof(int), "arr_fn");
}

/* 6. struct/union assignment/arg/return rejects ambiguous/POS functions */
void amb(int) __attribute__((overloadable));
void amb(double) __attribute__((overloadable));
void pos_only(const void *p __attribute__((pass_object_size(0))));
struct box { int v; };
void take_box(struct box b);

static struct box test_compound_reject(struct box s)
{
	s = amb;
	s = pos_only;
	take_box(amb);
	take_box(pos_only);
	return amb;
}

/*
 * check-name: overloadable-review-regress3
 * check-command: sparse -std=c11 -Wno-decl $file
 *
 * check-error-start
overloadable-review-regress3.c:18:28: warning: incorrect type in argument 1 (different base types)
overloadable-review-regress3.c:18:28:    expected int x
overloadable-review-regress3.c:18:28:    got void const *p
overloadable-review-regress3.c:19:29: warning: incorrect type in argument 1 (different base types)
overloadable-review-regress3.c:19:29:    expected int x
overloadable-review-regress3.c:19:29:    got void const *p
overloadable-review-regress3.c:20:39: warning: incorrect type in initializer (incompatible argument 1 (different base types))
overloadable-review-regress3.c:20:39:    expected double ( *fp )( ... )
overloadable-review-regress3.c:20:39:    got int ( * )( ... )
overloadable-review-regress3.c:35:21: error: call to 'fn_tie' is ambiguous
overloadable-review-regress3.c:29:8: candidate function
overloadable-review-regress3.c:28:5: candidate function
overloadable-review-regress3.c:82:13: error: address of overloaded function 'amb' is ambiguous
overloadable-review-regress3.c:75:6: candidate function
overloadable-review-regress3.c:74:6: candidate function
overloadable-review-regress3.c:83:13: error: cannot take address of function 'pos_only' with pass_object_size attribute
overloadable-review-regress3.c:84:18: error: address of overloaded function 'amb' is ambiguous
overloadable-review-regress3.c:75:6: candidate function
overloadable-review-regress3.c:74:6: candidate function
overloadable-review-regress3.c:85:18: error: cannot take address of function 'pos_only' with pass_object_size attribute
overloadable-review-regress3.c:86:16: error: address of overloaded function 'amb' is ambiguous
overloadable-review-regress3.c:75:6: candidate function
overloadable-review-regress3.c:74:6: candidate function
 * check-error-end
 */
