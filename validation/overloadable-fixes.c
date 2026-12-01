/*
 * Regression tests for overloadable, pass_object_size, and C23 attribute
 * placement fixes (C24, C26, C27, E33, E34, E35, E36).
 */
#define OV __attribute__((overloadable))
#define POS0 __attribute__((pass_object_size(0)))
#define IS(e, T) _Static_assert(_Generic((e), T: 1, default: 0), #e)

/* C24: K&R definition sharing identifier with prior static overloadable fn */
static int kr_decay(double x) OV;
int kr_decay(a)
	int a[10];
{
	a++;
	_Static_assert(sizeof(a) == sizeof(int *), "kr_decay");
	return a[0];
}

static int kr_nonconst_pos(double x) OV;
int kr_nonconst_pos(p)
	const void * POS0 p;
{
	(void)p;
	return 0;
}

static int proto_nonconst_pos(double x) OV;
int proto_nonconst_pos(const void * POS0 p)
{
	(void)p;
	return 0;
}

static int kr_tie(double x) OV;
int kr_tie(p)
	const void * const POS0 p;
{
	(void)p;
	return 1;
}
extern double kr_tie(const void *p) OV;
static void test_c24_tie(const void *p)
{
	IS(kr_tie(p), int);
}

static int kr_inherit_st(double x) OV;
static int kr_inherit_st(int *p);
int kr_inherit_st(a)
	int a[10];
{
	return a[0];
}

/* C26: Simultaneous sized/unsized outer array-pointer conversion + qual add */
extern int arr_q1(const int (*)[]) OV;
extern double arr_q1(void *) OV;
extern int arr_q2(const int (*)[]) OV;
extern double arr_q2(const void *) OV;
extern int arr_q3(const int (*)[]) OV;
extern double arr_q3(_Bool) OV;
extern int arr_q4(const int (*)[]) OV;
extern double arr_q4(const volatile int (*)[]) OV;
extern int arr_q5(const int (*)[3]) OV;
extern double arr_q5(void *) OV;
extern int arr_q6(int (*)[]) OV;
extern double arr_q6(void *) OV;

static void test_c26(int (*p)[3], int (*u)[])
{
	IS(arr_q1(p), double);
	IS(arr_q2(p), double);
	IS(arr_q3(p), double);
	(void)arr_q4(p);
	IS(arr_q5(u), double);
	IS(arr_q6(p), int);
}

/* C27: Non-const pass_object_size def preserves pass_obj_size */
extern int c27_ov(const void * POS0 p) OV;
double c27_ov(const void * POS0 p) OV
{
	(void)p;
	return 0.0;
}
int c27_nonov(const void * POS0 p)
{
	(void)p;
	return 0;
}
static void test_c27(void)
{
	int (*fp1)(const void *) = c27_nonov;
	double (*fp2)(const void *) = c27_ov;
	(void)fp1;
	(void)fp2;
}

/* E33: Non-overloadable typeof() and C11 f() pass_object_size bypasses */
extern int e33_f(const void * POS0 p);
extern int e33_g(const void *p);
extern __typeof__(e33_g) e33_f;

extern int e33_rev_src(const void * POS0 p);
extern __typeof__(e33_rev_src) e33_rev;
extern int e33_rev(const void *p);

extern int e33_c11(const void * POS0 p);
extern int e33_c11();

extern int e33_c11_conf(const void * POS0 p);
extern int e33_c11_conf();
extern int e33_c11_conf(const void *p);

static void test_e33(void)
{
	int (*fp1)(const void *) = e33_f;
	int (*fp2)() = e33_c11;
	void *vp = (void *)e33_c11;
	(void)fp1;
	(void)fp2;
	(void)vp;
}

/* E34: transparent_union rejects ambiguous overloads regardless of field order */
typedef union { int (*fp)(int); long x; } __attribute__((transparent_union)) tu1_t;
typedef union { long x; int (*fp)(int); } __attribute__((transparent_union)) tu2_t;
typedef union { int (*fp1)(int); double (*fp2)(double); } __attribute__((transparent_union)) tu3_t;
typedef union { int (*fp)(const void *); long x; } __attribute__((transparent_union)) tup_t;
extern void take_tu1(tu1_t u);
extern void take_tu2(tu2_t u);
extern void take_tu3(tu3_t u);
extern void take_tup(tup_t u);
extern int e34_ov2(int) OV;
extern double e34_ov2(double) OV;
extern int e34_ov1(int) OV;
extern int e34_ov_pos(const void *) OV;
extern int e34_ov_pos(const void * POS0) OV;
extern int e34_only_pos(const void * POS0);

static void test_e34(void)
{
	take_tu1(e34_ov2);
	take_tu2(e34_ov2);
	take_tu3(e34_ov2);
	take_tu1(e34_ov1);
	take_tup(e34_ov_pos);
	take_tup(e34_only_pos);
}

/* E35: Comma and statement expressions propagate FN_RESOLVE_ERROR cleanly */
extern int e35_ov(int) OV;
extern double e35_ov(double) OV;
int (*e35_gfp)(int) = (0, e35_ov);

static void test_e35(void)
{
	(0, e35_ov)(1, 2, 3);
	auto a1 = (0, e35_ov);
	({ e35_ov; })(1, 2, 3);
	auto a2 = ({ e35_ov; });
	int (*lfp)(int) = ({ e35_ov; });
	(void)a1;
	(void)a2;
	(void)lfp;
}

/* E36: C23 [[clang::overloadable]] / [[clang::pass_object_size]] placement */
__attribute__((unused)) [[clang::overloadable]] static int e36_ok(int x) { return x; }
extern void e36_bad1(const [[clang::pass_object_size(0)]] void *p);
static [[clang::overloadable]] int e36_bad2(int x) { return x; }
inline [[clang::overloadable]] int e36_bad3(int x) { return x; }
extern [[clang::overloadable]] int e36_bad4(int x);
extern int e36_bad5(int x) __attribute__((const)) [[clang::overloadable]];
extern void e36_bad6(int a[10] __attribute__((unused)) [[clang::pass_object_size(0)]]);
extern void e36_bad7(const void *p __attribute__((unused)) [[clang::pass_object_size(0)]]);
extern int e36_bad8(int x), e36_bad9(double x) __attribute__((const)) [[clang::overloadable]];

/* C17: Superseded unprototyped declaration + overloadable */
int c17_f();
int c17_f(int x);
int c17_f(double x) OV;
static int test_c17(void)
{
	return c17_f(1) + c17_f(1.5);
}

/* C18: File-scope extern after static pass_object_size conflict & addr ban */
static int c18_foo(const void * const POS0 p) { (void)p; return 0; }
extern int c18_foo(const void *p);
static int c18_bar(const void * const POS0 p) { (void)p; return 0; }
extern int c18_bar(const void * const POS0 p);
static void *test_c18_addr(void)
{
	return (void *)&c18_bar;
}

/* E5: C23 and GNU attributes in parenthesized declarator */
int (e5_c23_paren [[clang::overloadable]])(int x);
int (e5_c23_paren [[clang::overloadable]])(double x);
int (__attribute__((overloadable)) e5_gnu_paren)(int x);
int (__attribute__((overloadable)) e5_gnu_paren)(double x);
static int test_e5_paren(void)
{
	return e5_c23_paren(1) + e5_c23_paren(1.5) +
	       e5_gnu_paren(1) + e5_gnu_paren(1.5);
}

/* E12: cast/!ov FN_RESOLVE_ERROR, cleanup(overloaded), pass_object_size recovery, array-ptr completion */
extern int e12_ov(int x) OV;
extern int e12_ov(double x) OV;
extern void e12_cl(int *p) OV;
extern void e12_cl(double *p) OV;
struct E12S;
extern int e12_arr(struct E12S (*p)[10]) OV;
struct E12S { int a; };
extern int e12_arr(struct E12S (*p)[10]) OV;
extern void e12_pos_bad(const void * const __attribute__((pass_object_size(0, 1))) p);

static void test_e12(void)
{
	(void)(void *)e12_ov;
	(void)!e12_ov;
	int x __attribute__((cleanup(e12_cl))) = 0;
	(void)x;
}

/*
 * check-name: overloadable-fixes
 * check-command: sparse -Wsparse-error -std=c11 -Wno-decl -Wno-old-style-definition $file
 * check-exit-value: 1
 *
 * check-error-start
overloadable-fixes.c:20:21: error: 'pass_object_size' attribute only applies to constant pointer arguments
overloadable-fixes.c:28:24: error: 'pass_object_size' attribute only applies to constant pointer arguments
overloadable-fixes.c:81:15: error: 'pass_object_size' attribute only applies to constant pointer arguments
overloadable-fixes.c:102:26: error: conflicting 'pass_object_size' attribute on redeclaration of 'e33_f'
overloadable-fixes.c:100:12: previous declaration is here
overloadable-fixes.c:106:12: error: conflicting 'pass_object_size' attribute on redeclaration of 'e33_rev'
overloadable-fixes.c:105:32: previous declaration is here
overloadable-fixes.c:113:12: error: conflicting 'pass_object_size' attribute on redeclaration of 'e33_c11_conf'
overloadable-fixes.c:111:12: previous declaration is here
overloadable-fixes.c:170:28: error: 'clang::pass_object_size' attribute cannot be applied to types
overloadable-fixes.c:171:8: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-fixes.c:172:8: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-fixes.c:173:8: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-fixes.c:174:51: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-fixes.c:175:56: error: 'clang::pass_object_size' attribute cannot be applied to types
overloadable-fixes.c:176:60: error: 'clang::pass_object_size' attribute cannot be applied to types
overloadable-fixes.c:177:71: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-fixes.c:190:12: error: conflicting 'pass_object_size' attribute on redeclaration of 'c18_foo'
overloadable-fixes.c:189:12: previous declaration is here
overloadable-fixes.c:218:77: error: Expected ) after pass_object_size argument
overloadable-fixes.c:218:77: error: got ,
overloadable-fixes.c:74:21: error: call to 'arr_q4' is ambiguous
overloadable-fixes.c:63:15: candidate function
overloadable-fixes.c:62:12: candidate function
overloadable-fixes.c:81:8: error: symbol 'c27_ov' redeclared with different type (different base types):
overloadable-fixes.c:81:8:    double extern [addressable] [toplevel] c27_ov( ... )
overloadable-fixes.c:80:12: note: previously declared as:
overloadable-fixes.c:80:12:    int extern [addressable] [signed] [toplevel] c27_ov( ... )
overloadable-fixes.c:86:15: error: 'pass_object_size' attribute only applies to constant pointer arguments
overloadable-fixes.c:93:36: error: cannot take address of function 'c27_nonov' with pass_object_size attribute
overloadable-fixes.c:94:39: error: cannot take address of function 'c27_ov' with pass_object_size attribute
overloadable-fixes.c:117:36: error: cannot take address of function 'e33_f' with pass_object_size attribute
overloadable-fixes.c:118:24: error: cannot take address of function 'e33_c11' with pass_object_size attribute
overloadable-fixes.c:119:28: error: cannot take address of function 'e33_c11' with pass_object_size attribute
overloadable-fixes.c:143:18: error: address of overloaded function 'e34_ov2' is ambiguous
overloadable-fixes.c:135:15: candidate function
overloadable-fixes.c:134:12: candidate function
overloadable-fixes.c:144:18: error: address of overloaded function 'e34_ov2' is ambiguous
overloadable-fixes.c:135:15: candidate function
overloadable-fixes.c:134:12: candidate function
overloadable-fixes.c:145:18: error: address of overloaded function 'e34_ov2' is ambiguous
overloadable-fixes.c:135:15: candidate function
overloadable-fixes.c:134:12: candidate function
overloadable-fixes.c:148:18: error: cannot take address of function 'e34_only_pos' with pass_object_size attribute
overloadable-fixes.c:154:27: error: address of overloaded function 'e35_ov' is ambiguous
overloadable-fixes.c:153:15: candidate function
overloadable-fixes.c:152:12: candidate function
overloadable-fixes.c:158:13: error: address of overloaded function 'e35_ov' is ambiguous
overloadable-fixes.c:153:15: candidate function
overloadable-fixes.c:152:12: candidate function
overloadable-fixes.c:159:23: error: address of overloaded function 'e35_ov' is ambiguous
overloadable-fixes.c:153:15: candidate function
overloadable-fixes.c:152:12: candidate function
overloadable-fixes.c:159:21: error: incorrect type in initializer (invalid types)
overloadable-fixes.c:159:21:    expected bad type a1
overloadable-fixes.c:159:21:    got bad type
overloadable-fixes.c:160:12: error: address of overloaded function 'e35_ov' is ambiguous
overloadable-fixes.c:153:15: candidate function
overloadable-fixes.c:152:12: candidate function
overloadable-fixes.c:161:22: error: address of overloaded function 'e35_ov' is ambiguous
overloadable-fixes.c:153:15: candidate function
overloadable-fixes.c:152:12: candidate function
overloadable-fixes.c:161:20: error: incorrect type in initializer (invalid types)
overloadable-fixes.c:161:20:    expected bad type a2
overloadable-fixes.c:161:20:    got bad type
overloadable-fixes.c:162:30: error: address of overloaded function 'e35_ov' is ambiguous
overloadable-fixes.c:153:15: candidate function
overloadable-fixes.c:152:12: candidate function
overloadable-fixes.c:162:28: error: incorrect type in initializer (different base types)
overloadable-fixes.c:162:28:    expected int ( *lfp )( ... )
overloadable-fixes.c:162:28:    got bad type
overloadable-fixes.c:195:25: error: cannot take address of function 'c18_bar' with pass_object_size attribute
overloadable-fixes.c:195:17: error: incorrect type in return expression (different base types)
overloadable-fixes.c:195:17:    expected void *
overloadable-fixes.c:195:17:    got bad type
overloadable-fixes.c:222:23: error: address of overloaded function 'e12_ov' is ambiguous
overloadable-fixes.c:211:12: candidate function
overloadable-fixes.c:210:12: candidate function
overloadable-fixes.c:223:16: error: address of overloaded function 'e12_ov' is ambiguous
overloadable-fixes.c:211:12: candidate function
overloadable-fixes.c:210:12: candidate function
overloadable-fixes.c:224:38: error: 'cleanup' argument 'e12_cl' is not a single function
 * check-error-end
 */
