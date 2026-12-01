/* Diagnostic regression tests for overloadable & pass_object_size fixes (round 4) */

/* 6a. Parse-time warning cases first (before any error sets has_error) */
struct [[clang::overloadable]] s_lead_c23 { int x; };
struct __attribute__((overloadable)) s_lead_gnu { int x; };
struct s_trail_gnu { int x; } __attribute__((pass_object_size(0)));
enum e_c23 { E_C23 [[clang::overloadable]] };
enum e_gnu { E_GNU __attribute__((pass_object_size(0))) };

static void test_label_warn_attrs(void)
{
	[[clang::overloadable]] lbl_c23: (void)0;
	goto lbl_c23;
	lbl_gnu: __attribute__((pass_object_size(0)));
	goto lbl_gnu;
}

/* Valid: typeof_unqual strips _Atomic */
void pos_typeof_unqual_ok(typeof_unqual(void * _Atomic) const p __attribute__((pass_object_size(0))))
{
	(void)p;
}

/* 5. Reject _Atomic pointer parameters with pass_object_size / pass_dynamic_object_size */
void pos_atomic_proto(void * _Atomic p __attribute__((pass_object_size(0))));
void pdos_atomic_proto(void * _Atomic p __attribute__((pass_dynamic_object_size(0))));
void pos_atomic_const_def(void * const _Atomic p __attribute__((pass_object_size(0))))
{
	(void)p;
}
typedef void * _Atomic avp;
void pos_atomic_typedef(const avp p __attribute__((pass_object_size(0))))
{
	(void)p;
}
void pos_atomic_typeof(__typeof__(void * _Atomic) const p __attribute__((pass_object_size(0))))
{
	(void)p;
}

/* 6b. C23 type and statement attribute errors */
struct s_trail_c23 { int x; } [[clang::overloadable]];
enum e_fixed_trail : int __attribute__((unused)) [[clang::overloadable]] { EF_A };
enum : int __attribute__((unused)) [[clang::overloadable]] { EF_B } ef_anon;

unsigned long sz_arr = sizeof(int [2] __attribute__((unused)) [[clang::overloadable]]);
unsigned long sz_fn = sizeof(int (void) __attribute__((unused)) [[clang::overloadable]]);
unsigned long sz_paren = sizeof(int (*) __attribute__((unused)) [[clang::overloadable]]);

static void test_stmt_err_attrs(int x)
{
	switch (x) {
	[[clang::overloadable]] case 1:
		break;
	[[clang::overloadable]] default:
		break;
	}
	[[clang::overloadable]] ;
	[[clang::pass_object_size(0)]] ;
}

/* 7. Balanced-paren recovery when pass_object_size expression fails to parse */
void pos_recov(void *p __attribute__((pass_object_size(+, (1)))), int y)
{
	(void)p;
	(void)y;
}

/* 8. Nested function-pointer pass_object_size compatibility & redeclaration checks */
int np_only(void (*fp)(const void * __attribute__((pass_object_size(0)))))
	__attribute__((overloadable));
double np_only(int x) __attribute__((overloadable));

static void test_np_compat(void (*fp)(const void *))
{
	(void)np_only(fp);
}

int np_same_kind(void (*fp)(const void * __attribute__((pass_object_size(0)))))
	__attribute__((overloadable))
{
	(void)fp;
	return 1;
}
double np_same_kind(void (*fp)(const void * __attribute__((pass_object_size(1)))))
	__attribute__((overloadable))
{
	(void)fp;
	return 2.0;
}

int np_pos_pdos(void (*fp)(const void * __attribute__((pass_object_size(0)))))
	__attribute__((overloadable))
{
	(void)fp;
	return 1;
}
double np_pos_pdos(void (*fp)(const void * __attribute__((pass_dynamic_object_size(0)))))
	__attribute__((overloadable))
{
	(void)fp;
	return 2.0;
}

/*
 * check-name: overloadable-review-regress4-err
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
overloadable-review-regress4-err.c:4:8: warning: 'overloadable' attribute only applies to functions
overloadable-review-regress4-err.c:5:8: warning: 'overloadable' attribute only applies to functions
overloadable-review-regress4-err.c:6:31: warning: 'pass_object_size' attribute only applies to parameters
overloadable-review-regress4-err.c:7:20: warning: 'overloadable' attribute only applies to functions
overloadable-review-regress4-err.c:8:20: warning: 'pass_object_size' attribute only applies to parameters
overloadable-review-regress4-err.c:12:9: warning: 'overloadable' attribute only applies to functions
overloadable-review-regress4-err.c:14:18: warning: 'pass_object_size' attribute only applies to parameters
overloadable-review-regress4-err.c:25:23: error: 'pass_object_size' attribute only applies to pointer parameters
overloadable-review-regress4-err.c:26:24: error: 'pass_dynamic_object_size' attribute only applies to pointer parameters
overloadable-review-regress4-err.c:27:27: error: 'pass_object_size' attribute only applies to pointer parameters
overloadable-review-regress4-err.c:32:25: error: 'pass_object_size' attribute only applies to pointer parameters
overloadable-review-regress4-err.c:36:24: error: 'pass_object_size' attribute only applies to pointer parameters
overloadable-review-regress4-err.c:42:31: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress4-err.c:43:50: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress4-err.c:44:36: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress4-err.c:46:63: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress4-err.c:47:65: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress4-err.c:48:65: error: 'clang::overloadable' attribute cannot be applied to types
overloadable-review-regress4-err.c:53:9: error: 'clang::overloadable' attribute cannot be applied to a statement
overloadable-review-regress4-err.c:55:9: error: 'clang::overloadable' attribute cannot be applied to a statement
overloadable-review-regress4-err.c:58:9: error: 'clang::overloadable' attribute cannot be applied to a statement
overloadable-review-regress4-err.c:59:9: error: 'clang::pass_object_size' attribute cannot be applied to a statement
overloadable-review-regress4-err.c:63:56: error: Syntax error in unary expression
overloadable-review-regress4-err.c:63:55: error: 'pass_object_size' attribute takes one argument
overloadable-review-regress4-err.c:63:57: error: Expected ) after pass_object_size argument
overloadable-review-regress4-err.c:63:57: error: got ,
overloadable-review-regress4-err.c:76:22: error: no matching function for call to 'np_only'
overloadable-review-regress4-err.c:72:8: candidate function
overloadable-review-regress4-err.c:70:5: candidate function
overloadable-review-regress4-err.c:85:8: error: symbol 'np_same_kind' redeclared with different type (different base types):
overloadable-review-regress4-err.c:85:8:    double extern [addressable] [toplevel] np_same_kind( ... )
overloadable-review-regress4-err.c:79:5: note: previously declared as:
overloadable-review-regress4-err.c:79:5:    int extern [addressable] [signed] [toplevel] np_same_kind( ... )
overloadable-review-regress4-err.c:98:8: error: symbol 'np_pos_pdos' redeclared with different type (different base types):
overloadable-review-regress4-err.c:98:8:    double extern [addressable] [toplevel] np_pos_pdos( ... )
overloadable-review-regress4-err.c:92:5: note: previously declared as:
overloadable-review-regress4-err.c:92:5:    int extern [addressable] [signed] [toplevel] np_pos_pdos( ... )
 * check-error-end
 */
