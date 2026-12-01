/* 1. Multilevel qualification conversion for pointer-to-array-of-pointers */
extern int pa_ov(const int * const (*p)[4]) __attribute__((overloadable));
extern double pa_ov(void *p) __attribute__((overloadable));
static void test_pa_ov(int * (*pa)[4])
{
	_Static_assert(_Generic(pa_ov(pa), int: 1, default: 0), "pa_ov qual adjust");
}

/* 2. Non-const pass_object_size in function definitions vs declarations */
extern int pos_decl_nonconst(const void * __attribute__((pass_object_size(0))) p);
static int pos_def_nonconst(const void * __attribute__((pass_object_size(0))) p) { (void)p; return 0; }
static int pos_def_arr_nonconst(int p[] __attribute__((pass_object_size(0)))) { (void)p; return 0; }
static int pos_def_const(const void * const __attribute__((pass_object_size(0))) p) { (void)p; return 0; }
static int pos_def_arr_const(int p[const] __attribute__((pass_object_size(0)))) { (void)p; return 0; }

/* 3. C23 [[clang::pass_object_size(0)]] and [[clang::overloadable]] in type positions are rejected */
extern void c23_pos_type_bad(const void * [[clang::pass_object_size(0)]] p);
extern void c23_pos_decl_ok(const void * p [[clang::pass_object_size(0)]]);
extern int * [[clang::overloadable]] c23_ov_ptr_type_bad(int x);
extern int c23_ov_fn_type_bad(int x) [[clang::overloadable]];
extern void c23_pos_fn_type_bad(const void *p) [[clang::pass_object_size(0)]];
extern void c23_ov_arr_type_bad(int a[10] [[clang::overloadable]]);
extern void c23_pos_arr_type_bad(int a[10] [[clang::pass_object_size(0)]]);
extern int c23_fn_type_plus_gnu_ov(int x) [[gnu::const]] __attribute__((overloadable));
extern double c23_fn_type_plus_gnu_ov(double x) __attribute__((overloadable));

/* 4. pass_object_size(0) vs pass_dynamic_object_size(0) redeclaration conflict */
extern void pos_dyn_conf(const void * __attribute__((pass_object_size(0))) p);
extern void pos_dyn_conf(const void * __attribute__((pass_dynamic_object_size(0))) p);

/* 5. Duplicate pass_object_size across separate attribute positions */
extern void pos_dup_sep(const void * __attribute__((pass_object_size(0))) p __attribute__((pass_object_size(1))));

/* 6. No secondary diagnostic cascade on ambiguous overload in ==, ?:, _Generic */
extern int amb_ov(int x) __attribute__((overloadable));
extern double amb_ov(double x) __attribute__((overloadable));
static void test_no_cascade(int (*fp)(int), int cond)
{
	(void)(fp == amb_ov);
	int (*t1)(int) = cond ? amb_ov : (int (*)(int))0;
	(void)t1;
	(void)_Generic(amb_ov, int (*)(int): 1, default: 0);
}

/* 7. Overloaded function-pointer resolution in return, struct init, &&, variadic, ({}) */
extern int res_ov(int x) __attribute__((overloadable));
extern double res_ov(double x) __attribute__((overloadable));
extern void take_var(int n, ...);

static int (*ret_ov_fp(void))(int)
{
	return res_ov;
}

struct fp_holder { int (*f)(int); };
static void test_fp_contexts(void)
{
	struct fp_holder h = { res_ov };
	(void)h;
	(void)(res_ov && 1);
	take_var(1, res_ov);
	(void)({ res_ov; });
}

/* 8. Incomplete-to-complete array pointer conversion T (*)[] -> T (*)[N] */
extern int unsized_arr_ov1(int (*)[10]) __attribute__((overloadable));
extern double unsized_arr_ov1(void *) __attribute__((overloadable));
extern int unsized_arr_ov2(int (*)[10]) __attribute__((overloadable));
extern double unsized_arr_ov2(const int (*)[10]) __attribute__((overloadable));

static void test_unsized_arr_ov(int (*p)[])
{
	_Static_assert(_Generic(unsized_arr_ov1(p), int: 1, double: 2) == 1,
		       "unsized->sized beats void*");
	_Static_assert(_Generic(unsized_arr_ov2(p), int: 1, double: 2) == 1,
		       "unsized->int(*)[10] beats const int(*)[10]");
}

/*
 * check-name: overloadable review regressions
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
overloadable-review-regress.c:6:39: warning: incorrect type in argument 1 (different modifiers)
overloadable-review-regress.c:6:39:    expected int const *const ( *p )[4]
overloadable-review-regress.c:6:39:    got int *( *pa )[4]
overloadable-review-regress.c:17:43: error: 'clang::pass_object_size' attribute cannot be applied to types
overloadable-review-regress.c:19:14: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress.c:20:38: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress.c:21:48: error: 'clang::pass_object_size' attribute cannot be applied to types
overloadable-review-regress.c:22:43: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress.c:23:44: error: 'clang::pass_object_size' attribute cannot be applied to types
overloadable-review-regress.c:29:13: error: conflicting 'pass_object_size' attribute on redeclaration of 'pos_dyn_conf'
overloadable-review-regress.c:28:13: previous declaration is here
overloadable-review-regress.c:32:108: error: 'pass_object_size' attribute can only be applied once per parameter
overloadable-review-regress.c:11:29: error: 'pass_object_size' attribute only applies to constant pointer arguments
overloadable-review-regress.c:12:33: error: 'pass_object_size' attribute only applies to constant pointer arguments
overloadable-review-regress.c:39:22: error: address of overloaded function 'amb_ov' is ambiguous
overloadable-review-regress.c:36:15: candidate function
overloadable-review-regress.c:35:12: candidate function
overloadable-review-regress.c:40:33: error: address of overloaded function 'amb_ov' is ambiguous
overloadable-review-regress.c:36:15: candidate function
overloadable-review-regress.c:35:12: candidate function
overloadable-review-regress.c:42:24: error: address of overloaded function 'amb_ov' is ambiguous
overloadable-review-regress.c:36:15: candidate function
overloadable-review-regress.c:35:12: candidate function
overloadable-review-regress.c:60:16: error: address of overloaded function 'res_ov' is ambiguous
overloadable-review-regress.c:47:15: candidate function
overloadable-review-regress.c:46:12: candidate function
overloadable-review-regress.c:61:21: error: address of overloaded function 'res_ov' is ambiguous
overloadable-review-regress.c:47:15: candidate function
overloadable-review-regress.c:46:12: candidate function
overloadable-review-regress.c:62:18: error: address of overloaded function 'res_ov' is ambiguous
overloadable-review-regress.c:47:15: candidate function
overloadable-review-regress.c:46:12: candidate function
 * check-error-end
 */
