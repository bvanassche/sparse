#define OV __attribute__((overloadable))
#define FORCE __attribute__((force))
#define IS(e, T) _Static_assert(_Generic((e), T: 1, default: 0), #e)

/* 1. -Wsparse-error: no uninitialized typediff UB or pass_object_size cascade */
extern int ov1(int x) OV;
extern double ov1(double x) OV;
static void *ret_amb_ov(void) { return ov1; }

extern double pos_ov(const void * __attribute__((pass_object_size(0))) p) OV;
extern int pos_ov(int x) OV;
static void test_pos_no_cascade(void)
{
	double (*fp)(const void *) = pos_ov;
	(void)fp;
}

/* 2. Array-bracket [const] vs element const (typedef array) and nested ptr */
static void arr_const_body(int a[const 10])
{
	a[0] = 42;
	a = (void *)0;
}
static int arr_const_ov(int a[const 10]) OV { return a[0]; }
static double arr_const_ov(const int *a) OV { return *a; }
static void ptr_to_arr_const(int (*p)[const 10])
{
	p = (void *)0;
	(void)p;
}
typedef int Arr10[10];
static int pos_td_arr_bad(const Arr10 p __attribute__((pass_object_size(0))))
{
	(void)p;
	return 0;
}
static int pos_arr_const_ok(int p[const] __attribute__((pass_object_size(0))))
{
	p[0] = 1;
	return p[0];
}

/* 3. Reused typedef __typeof__(fn) across multiple overload sets & redecl */
extern int real_i(int);
typedef __typeof__(real_i) td_i_t;

extern td_i_t td_f;
extern double td_f(double) OV;
extern td_i_t td_g;
extern double td_g(double) OV;
extern int td_h(int) OV;
extern td_i_t td_h;

static void test_td_typeof(void)
{
	IS(td_f(1), int);
	IS(td_g(1), int);
}

/* 4. Inline pass_object_size / pass_dynamic_object_size definitions (uncalled) */
static inline int pos_inline_bad(const void * __attribute__((pass_object_size(0))) p)
{
	(void)p;
	return 0;
}
extern inline __attribute__((__gnu_inline__, __overloadable__))
int pos_fortify_bad(const void * __attribute__((pass_dynamic_object_size(0))) p)
{
	(void)p;
	return 0;
}
static inline int pos_inline_ok(const void * const __attribute__((pass_object_size(0))) p)
{
	(void)p;
	return 0;
}

/* 5. inherit_static() with __typeof__ in both directions */
extern double real_d(double);
static int st_f1(int x) OV { return x; }
__typeof__(real_d) st_f1;
float st_f1(double x) { return 0; }

static __typeof__(real_i) st_f2;
float st_f2(double x) OV;
double st_f2(double x) OV { return x; }

/* 6. Calling overloaded / pass_object_size fn via _Generic & __builtin_choose_expr */
extern long other_i(int x);
extern int pos_only(const void * __attribute__((pass_object_size(0))) p);
static void test_generic_choose_call(void)
{
	IS(_Generic(0, int: ov1, default: other_i)(1), int);
	IS(_Generic(0, int: &ov1, default: &other_i)(1), int);
	IS(__builtin_choose_expr(1, ov1, other_i)(1), int);
	(void)_Generic(0, int: pos_only, default: other_i)((void *)0);
	(void)_Generic(0, int: &pos_only, default: &other_i)((void *)0);
}

/* 7. UTF-16 / UTF-32 string literal exact match vs narrow/wide deprecated ambiguity */
extern int str_u16(__CHAR16_TYPE__ *p) OV;
extern double str_u16(const __CHAR16_TYPE__ *p) OV;
extern int str_u32(__CHAR32_TYPE__ *p) OV;
extern double str_u32(const __CHAR32_TYPE__ *p) OV;
extern int str_wide(__WCHAR_TYPE__ *p) OV;
extern double str_wide(const __WCHAR_TYPE__ *p) OV;
static void test_unicode_strlits(void)
{
	IS(str_u16(u"abc"), int);
	IS(str_u32(U"abc"), int);
	(void)str_wide(L"abc");
}

/* 8. __force parameters with overloaded & pass_object_size functions */
extern void take_force(void FORCE *p);
extern void take_force_fp(int (FORCE *fp)(int));
static void test_force_args(void)
{
	take_force(ov1);
	take_force(&ov1);
	take_force(pos_only);
	take_force(&pos_only);
	take_force_fp(ov1);
}

/* 9. C23 [[clang::overloadable]] / [[clang::pass_object_size(0)]] after type specifiers */
extern int [[clang::overloadable]] c23_ov_after_type(int x);
extern void c23_pos_after_type(const void [[clang::pass_object_size(0)]] *p);

/* 10. GNU binary ternary ov ?: fp (no cascade) & transparent_union (single error) */
typedef union { void *vp; char *cp; } __attribute__((transparent_union)) tu_ptr_t;
extern void take_tu(tu_ptr_t u);
static void test_elvis_and_tu(void)
{
	int (*fp)(int) = ov1 ?: (int (*)(int))0;
	(void)fp;
	take_tu(ov1);
}

/* 11. Bitwise types, forward declarations, and overloads returning fn pointers */
typedef unsigned int __attribute__((bitwise)) bw1_t;
typedef unsigned int __attribute__((bitwise)) bw2_t;
extern int bw_ov(bw1_t x) OV;
extern double bw_ov(bw2_t x) OV;
extern long bw_ov(int x) OV;
struct FwdS;
extern int fwd_ov(struct FwdS *p) OV;
extern double fwd_ov(void *p) OV;
extern int (*ret_fp_ov(int x))(double) OV;
extern double (*ret_fp_ov(double x))(int) OV;
static void test_bw_fwd_retfp(bw1_t a, bw2_t b, struct FwdS *fs,
			      int *ip, const int *cip)
{
	IS(arr_const_ov(ip), int);
	IS(arr_const_ov(cip), double);
	IS(bw_ov(a), int);
	IS(bw_ov(b), double);
	IS(bw_ov(~a), int);
	IS(bw_ov(0), long);
	IS(fwd_ov(fs), int);
	IS(ret_fp_ov(1)(2.0), int);
	IS(ret_fp_ov(1.0)(2), double);
	(void)pos_arr_const_ok(ip);
	(void)pos_inline_ok(cip);
	(void)arr_const_body;
	(void)ptr_to_arr_const;
}

/*
 * check-name: overloadable review regressions 2
 * check-command: sparse -Wsparse-error -std=c23 -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
overloadable-review-regress2.c:52:15: error: redeclaration of 'td_h' must have the 'overloadable' attribute
overloadable-review-regress2.c:61:34: error: 'pass_object_size' attribute only applies to constant pointer arguments
overloadable-review-regress2.c:67:21: error: 'pass_dynamic_object_size' attribute only applies to constant pointer arguments
overloadable-review-regress2.c:127:12: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress2.c:128:43: error: 'clang::pass_object_size' attribute cannot be applied to types
overloadable-review-regress2.c:8:40: error: address of overloaded function 'ov1' is ambiguous
overloadable-review-regress2.c:7:15: candidate function
overloadable-review-regress2.c:6:12: candidate function
overloadable-review-regress2.c:14:38: error: cannot take address of function 'pos_ov' with pass_object_size attribute
overloadable-review-regress2.c:22:9: error: assignment to const expression
overloadable-review-regress2.c:32:27: error: 'pass_object_size' attribute only applies to constant pointer arguments
overloadable-review-regress2.c:82:7: error: symbol 'st_f1' redeclared with different type (different type sizes):
overloadable-review-regress2.c:82:7:    float extern [addressable] [toplevel] st_f1( ... )
overloadable-review-regress2.c:81:20: note: previously declared as:
overloadable-review-regress2.c:81:20:    double [addressable] [toplevel] st_f1( ... )
overloadable-review-regress2.c:86:8: error: symbol 'st_f2' redeclared with different type (different type sizes):
overloadable-review-regress2.c:86:8:    double extern [addressable] [toplevel] st_f2( ... )
overloadable-review-regress2.c:85:7: note: previously declared as:
overloadable-review-regress2.c:85:7:    float extern [addressable] [toplevel] st_f2( ... )
overloadable-review-regress2.c:97:33: error: cannot take address of function 'pos_only' with pass_object_size attribute
overloadable-review-regress2.c:111:23: error: call to 'str_wide' is ambiguous
overloadable-review-regress2.c:106:15: candidate function
overloadable-review-regress2.c:105:12: candidate function
overloadable-review-regress2.c:119:20: error: address of overloaded function 'ov1' is ambiguous
overloadable-review-regress2.c:7:15: candidate function
overloadable-review-regress2.c:6:12: candidate function
overloadable-review-regress2.c:120:21: error: address of overloaded function 'ov1' is ambiguous
overloadable-review-regress2.c:7:15: candidate function
overloadable-review-regress2.c:6:12: candidate function
overloadable-review-regress2.c:121:20: error: cannot take address of function 'pos_only' with pass_object_size attribute
overloadable-review-regress2.c:122:21: error: cannot take address of function 'pos_only' with pass_object_size attribute
overloadable-review-regress2.c:135:26: error: address of overloaded function 'ov1' is ambiguous
overloadable-review-regress2.c:7:15: candidate function
overloadable-review-regress2.c:6:12: candidate function
overloadable-review-regress2.c:137:17: error: address of overloaded function 'ov1' is ambiguous
overloadable-review-regress2.c:7:15: candidate function
overloadable-review-regress2.c:6:12: candidate function
 * check-error-end
 */
