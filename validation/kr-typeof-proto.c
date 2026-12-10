/*
 * Per C11 6.7.6.3p14-p15 and 6.2.7p3, typeof() applied to a K&R function
 * definition without a visible prior prototype yields an unprototyped
 * function type (not carrying kr_args), whereas a visible prior prototype
 * yields the composite prototype.
 */
int kr_float(x)
	float x;
{
	return (int)x;
}

__typeof__(kr_float) g_flt_1;
int g_flt_1(int x) { return x; }

__typeof__(kr_float) g_flt_2;
int g_flt_2(int a, int b) { return a + b; }

__typeof_unqual__(kr_float) g_flt_u;
int g_flt_u(int x) { return x; }

typedef __typeof__(kr_float) kr_flt_fn_t;
kr_flt_fn_t g_flt_td;
int g_flt_td(int x) { return x; }

int kr_int(x)
	int x;
{
	return x;
}

__typeof__(kr_int) g_int_2;
int g_int_2(int a, int b) { return a + b; }

int kr_empty()
{
	return 0;
}

__typeof__(kr_empty) g_emp_1;
int g_emp_1(int x) { return x; }

/* Pointer / comma / conditional forms must also strip kr_args. */
int f_two(int a, int b) { return a + b; }
__typeof__(&kr_float) fp_addr = f_two;
__typeof__((void)0, kr_float) fp_comma = f_two;
__typeof__(1 ? kr_float : kr_float) fp_cond = f_two;

/* Out-of-scope block prototype must not leak into file-scope typeof(). */
void scope_fn(void)
{
	int kr_scoped(double);
	(void)kr_scoped;
}

int kr_scoped(x)
	float x;
{
	return (int)x;
}

__typeof__(kr_scoped) g_scoped;
int g_scoped(int x) { return x; }

/* Visible prior prototype must be preserved in typeof() and typeof(&f). */
int kr_proto(double);
int kr_proto(x)
	float x;
{
	return (int)x;
}

__typeof__(kr_proto) g_proto_ok;
int g_proto_ok(double x) { return (int)x; }

__typeof__(kr_proto) g_proto_bad;
int g_proto_bad(int x) { return x; }

__typeof__(&kr_proto) fp_proto_bad = f_two;

int kr_emp_proto(void);
int kr_emp_proto()
{
	return 0;
}

__typeof__(kr_emp_proto) g_emp_proto_ok;
int g_emp_proto_ok(void) { return 0; }

__typeof__(kr_emp_proto) g_emp_proto_bad;
int g_emp_proto_bad(int x) { return x; }

/* Composite return type from earlier unprototyped decl updates kr_proto. */
static inline int (*kr_comp_ret())(int);
static inline int (*kr_comp_ret(double))();
static inline int (*kr_comp_ret(x))()
	float x;
{
	return (void *)0;
}

__typeof__(kr_comp_ret) g_comp_ret_ok;
int (*g_comp_ret_ok(double x))(int) { (void)x; return (void *)0; }

__typeof__(kr_comp_ret) g_comp_ret_bad;
int (*g_comp_ret_bad(double x))(int, int) { (void)x; return (void *)0; }

int (*kr_comp_body())(int);
int (*kr_comp_body(double))();
int (*kr_comp_body(x))()
	float x;
{
	__typeof__(kr_comp_body) *p;
	int (*(*bad_ret)(double))(int, int) = p;
	(void)bad_ret;
	return (void *)0;
}

/* Trailing non-definition redeclarations (checked via deferred duplicates). */
__typeof__(kr_float) h_flt_1;
int h_flt_1(int);

__typeof__(kr_float) h_flt_2;
int h_flt_2(int, int);

__typeof__(kr_int) h_int_2;
int h_int_2(int, int);

__typeof__(kr_empty) h_emp_1;
int h_emp_1(int);

__typeof__(kr_proto) h_proto_ok;
int h_proto_ok(double);

__typeof__(kr_proto) h_proto_bad;
int h_proto_bad(int);

__typeof__(kr_emp_proto) h_emp_proto_bad;
int h_emp_proto_bad(int);

/*
 * check-name: kr-typeof-proto
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
kr-typeof-proto.c:8:9: warning: non-ANSI definition of function 'kr_float'
kr-typeof-proto.c:27:9: warning: non-ANSI definition of function 'kr_int'
kr-typeof-proto.c:35:14: warning: non-ANSI function declaration of function 'kr_empty'
kr-typeof-proto.c:57:9: warning: non-ANSI definition of function 'kr_scoped'
kr-typeof-proto.c:68:9: warning: non-ANSI definition of function 'kr_proto'
kr-typeof-proto.c:82:18: warning: non-ANSI function declaration of function 'kr_emp_proto'
kr-typeof-proto.c:94:33: warning: non-ANSI function declaration of function 'kr_comp_ret'
kr-typeof-proto.c:97:9: warning: non-ANSI definition of function 'kr_comp_ret'
kr-typeof-proto.c:108:20: warning: non-ANSI function declaration of function 'kr_comp_body'
kr-typeof-proto.c:111:9: warning: non-ANSI definition of function 'kr_comp_body'
kr-typeof-proto.c:77:5: error: symbol 'g_proto_bad' redeclared with different type (incompatible argument 1 (different base types)):
kr-typeof-proto.c:77:5:    int extern [addressable] [signed] [toplevel] g_proto_bad( ... )
kr-typeof-proto.c:76:22: note: previously declared as:
kr-typeof-proto.c:76:22:    int extern [addressable] [signed] [toplevel] g_proto_bad( ... )
kr-typeof-proto.c:79:38: warning: incorrect type in initializer (incompatible argument 1 (different base types))
kr-typeof-proto.c:79:38:    expected int ( *[addressable] [toplevel] fp_proto_bad )( ... )
kr-typeof-proto.c:79:38:    got int ( * )( ... )
kr-typeof-proto.c:91:5: error: symbol 'g_emp_proto_bad' redeclared with different type (different argument counts):
kr-typeof-proto.c:91:5:    int extern [addressable] [signed] [toplevel] g_emp_proto_bad( ... )
kr-typeof-proto.c:90:26: note: previously declared as:
kr-typeof-proto.c:90:26:    int extern [addressable] [signed] [toplevel] g_emp_proto_bad( ... )
kr-typeof-proto.c:106:5: error: symbol 'g_comp_ret_bad' redeclared with different type (different argument counts):
kr-typeof-proto.c:106:5:    int ( *extern [addressable] [toplevel] g_comp_ret_bad( ... ) )( ... )
kr-typeof-proto.c:105:25: note: previously declared as:
kr-typeof-proto.c:105:25:    int ( *extern [addressable] [toplevel] g_comp_ret_bad( ... ) )( ... )
kr-typeof-proto.c:114:47: warning: incorrect type in initializer (different argument counts)
kr-typeof-proto.c:114:47:    expected int ( *( *bad_ret )( ... ) )( ... )
kr-typeof-proto.c:114:47:    got int ( *( *p )( ... ) )( ... )
kr-typeof-proto.c:136:5: error: symbol 'h_proto_bad' redeclared with different type (incompatible argument 1 (different base types)):
kr-typeof-proto.c:136:5:    int extern [addressable] [signed] [toplevel] h_proto_bad( ... )
kr-typeof-proto.c:135:22: note: previously declared as:
kr-typeof-proto.c:135:22:    int extern [addressable] [signed] [toplevel] h_proto_bad( ... )
kr-typeof-proto.c:139:5: error: symbol 'h_emp_proto_bad' redeclared with different type (different argument counts):
kr-typeof-proto.c:139:5:    int extern [addressable] [signed] [toplevel] h_emp_proto_bad( ... )
kr-typeof-proto.c:138:26: note: previously declared as:
kr-typeof-proto.c:138:26:    int extern [addressable] [signed] [toplevel] h_emp_proto_bad( ... )
 * check-error-end
 */
