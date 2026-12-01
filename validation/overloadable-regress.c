/*
 * Regression tests for __attribute__((overloadable)) and pass_object_size:
 * - block-scope overload chains popping cleanly on end_scope()
 * - T (*)[N] -> T (*)[] vs void *
 * - T * -> void * vs void * -> T * vs _Bool ranking
 * - SYM_FN <-> void * rejection
 * - nullptr_t lvalue
 * - K&R + overloadable, typeof + overloadable
 * - pass_object_size tie-breaker, SYM_FN param validation, C23 clang:: attrs
 * - unresolved overload in ==, cast, goto *
 * - UTF-8 u8"" string literal exemption
 */

/* 1. Block-scope overload chain must pop cleanly */
static int outer_fn(int x) { return x; }

static int test_block_scope_pop(void)
{
	{
		extern int outer_fn(int);
		extern double outer_fn(double) __attribute__((overloadable));
		(void)outer_fn(1.0);
	}
	return outer_fn(42);
}

/* 2. T (*)[N] -> T (*)[] beats T (*)[N] -> void * */
extern int arr_ptr_ov(int (*)[]) __attribute__((overloadable));
extern double arr_ptr_ov(void *) __attribute__((overloadable));
static void test_arr_ptr_ov(void)
{
	int a[4];
	_Static_assert(_Generic(arr_ptr_ov(&a), int: 1, default: 0), "T(*)[] beats void*");
}

/* 3. T * -> void * beats T * -> _Bool; void * -> _Bool beats void * -> T * (matches Clang) */
extern int ptr_vs_bool(void *) __attribute__((overloadable));
extern double ptr_vs_bool(_Bool) __attribute__((overloadable));
extern int vptr_vs_bool(int *) __attribute__((overloadable));
extern double vptr_vs_bool(_Bool) __attribute__((overloadable));
static void test_ptr_bool_rank(int *ip, void *vp)
{
	_Static_assert(_Generic(ptr_vs_bool(ip), int: 1, default: 0), "void* beats _Bool");
	_Static_assert(_Generic(vptr_vs_bool(vp), double: 1, default: 0), "_Bool beats void*->T*");
}

/* 4. Function pointer does not implicitly convert to void * */
extern int fn_vs_void(void *) __attribute__((overloadable));
extern double fn_vs_void(void (*)(void)) __attribute__((overloadable));
static void dummy_void_fn(void) {}
static void test_fn_vs_void(void)
{
	_Static_assert(_Generic(fn_vs_void(dummy_void_fn), double: 1, default: 0),
		       "fn ptr exact beats void*");
}

/* 5. C23 nullptr_t lvalue */
extern int np_ov(int *) __attribute__((overloadable));
extern double np_ov(int) __attribute__((overloadable));
static void test_nullptr_lval(void)
{
	typeof(nullptr) np = nullptr;
	_Static_assert(_Generic(np_ov(np), int: 1, default: 0), "nullptr_t lval");
}

/* 6. C23 [[clang::overloadable]] and [[clang::pass_object_size(0)]] + tie-breaker */
[[clang::overloadable]] extern int pos_tie(const void * p [[clang::pass_object_size(0)]]);
[[clang::overloadable]] extern double pos_tie(const void *p);
static void test_pos_tie(void)
{
	char buf[8];
	_Static_assert(_Generic(pos_tie(buf), int: 1, default: 0), "pos wins tie-break");
}

/* 7. typeof + overloadable */
typedef int fn_i_t(int);
extern typeof(fn_i_t) ty_ov __attribute__((overloadable));
extern double ty_ov(double) __attribute__((overloadable));
static void test_typeof_ov(void)
{
	_Static_assert(_Generic(ty_ov(1), int: 1, default: 0), "typeof ov int");
	_Static_assert(_Generic(ty_ov(1.0), double: 1, default: 0), "typeof ov double");
}

/* 8. C11/C23 u8"" string literal */
extern int u8_ov(const char *) __attribute__((overloadable));
extern double u8_ov(const unsigned char *) __attribute__((overloadable));
static void test_u8_ov(void)
{
	(void)u8_ov(u8"hi");
}

/* 9. pass_object_size on fn/fn-ptr params (valid in Clang) vs non-pointer (error),
 *    and unresolved overload in ==, cast, goto * */
extern int ok_pos_fnptr(void (* fp [[clang::pass_object_size(0)]])(void));
extern int ok_pos_fn(void fp(void) __attribute__((pass_object_size(0))));
extern int bad_pos_int(int x __attribute__((pass_object_size(0))));
extern int unres_ov(int) __attribute__((overloadable));
extern double unres_ov(double) __attribute__((overloadable));

static void test_unresolved_errors(void)
{
	int a = (unres_ov == 0);
	int b = (int)(long)unres_ov;
	(void)a; (void)b;
	goto *unres_ov;
}

#if !__has_extension(attribute_overloadable) || !__has_feature(attribute_overloadable)
#error attribute_overloadable feature/extension must be reported
#endif

/* transparent_union parameter ranking */
typedef union { int *ip; long *lp; } __attribute__((transparent_union)) tu_t;
struct tu_r1;
struct tu_r2;
static struct tu_r1 *__attribute__((overloadable)) tu_fn(tu_t);
static struct tu_r2 *__attribute__((overloadable)) tu_fn(char *);
static void test_transparent_union_ov(int *ip)
{
	static_assert(_Generic(tu_fn(ip), struct tu_r1 *: 1, default: 0));
}

/* Unprototyped function pointer parameter matches compatible prototyped fn */
static struct tu_r1 *__attribute__((overloadable)) kr_fn(int (*)());
static struct tu_r2 *__attribute__((overloadable)) kr_fn(long);
static int kr_pv(void);
static void test_kr_fnptr_ov(void)
{
	static_assert(_Generic(kr_fn(kr_pv), struct tu_r1 *: 1, default: 0));
}

static void use_all(void)
{
	(void)test_block_scope_pop();
	test_arr_ptr_ov();
	test_ptr_bool_rank((int *)0, (void *)0);
	test_fn_vs_void();
	test_nullptr_lval();
	test_pos_tie();
	test_typeof_ov();
	test_u8_ov();
	test_unresolved_errors();
	test_transparent_union_ov((int *)0);
	test_kr_fnptr_ov();
}

/*
 * check-name: overloadable-regress
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
overloadable-regress.c:97:24: error: 'pass_object_size' attribute only applies to pointer parameters
overloadable-regress.c:103:18: error: address of overloaded function 'unres_ov' is ambiguous
overloadable-regress.c:99:15: candidate function
overloadable-regress.c:98:12: candidate function
overloadable-regress.c:104:28: error: address of overloaded function 'unres_ov' is ambiguous
overloadable-regress.c:99:15: candidate function
overloadable-regress.c:98:12: candidate function
overloadable-regress.c:106:15: error: address of overloaded function 'unres_ov' is ambiguous
overloadable-regress.c:99:15: candidate function
overloadable-regress.c:98:12: candidate function
 * check-error-end
 */
