/*
 * Per C11 6.2.7p3-p5, composite type formation for redeclared declarations
 * containing unprototyped function types is recursive across function
 * pointers, arrays, return types, parameter lists, and multiple visible
 * compatible declarations, without mutating shared typedef nodes.
 */
extern double (*fp)(double);
extern double (*fp)();

extern double (*arr[2])(double);
extern double (*arr[2])();

extern double (*f_ret(void))(double);
extern double (*f_ret(void))();

extern void f_param(double (*cb)(double));
extern void f_param(double (*cb)());

extern void f_pair(double (*a)(double), double (*b)());
extern void f_pair(double (*a)(), double (*b)(double));

extern void f3(double (*a)(double), double (*b)(), double (*c)());
extern void f3(double (*a)(), double (*b)(double), double (*c)());
extern void f3(double (*a)(), double (*b)(), double (*c)(double));

typedef double (*unproto_fp_t)();
extern double (*td_fp)(double);
extern unproto_fp_t td_fp;
extern unproto_fp_t other_td_fp;

static int bad_int_fn(int x)
{
	return x;
}

extern int (*init_fp)(double);
int (*init_fp)() = bad_int_fn;

static double good_dbl_fn(double x)
{
	return x;
}

static double bad_dbl_int_fn(int x)
{
	return x;
}

extern double (*f_ret_def(void))(double);
double (*f_ret_def(void))()
{
	if (0)
		return good_dbl_fn;
	return bad_dbl_int_fn;
}

extern void f_param_def(double (*cb)(double));
void f_param_def(double (*cb)())
{
	double (*bad)(int) = cb;
	(void)bad;
	cb(1.0);
	cb();
}

void use_all(void)
{
	double (*b1)(int) = fp;
	double (*b2)(int) = arr[0];
	double (*b3)(int) = f_ret();
	void (*b4)(double (*)(int)) = f_param;
	void (*b5a)(double (*)(int), double (*)(double)) = f_pair;
	void (*b5b)(double (*)(double), double (*)(int)) = f_pair;
	void (*b6)(double (*)(int), double (*)(double), double (*)(double)) = f3;
	double (*b7)(int) = td_fp;
	double (*ok_other)(int) = other_td_fp;

	(void)b1; (void)b2; (void)b3; (void)b4;
	(void)b5a; (void)b5b; (void)b6; (void)b7; (void)ok_other;

	fp(1.0);
	fp();
	f_ret()(1.0);
	f_ret()();
}

/*
 * check-name: unprototyped-fn-nested-composite
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
unprototyped-fn-nested-composite.c:37:20: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-nested-composite.c:37:20:    expected int ( *[addressable] [toplevel] init_fp )( ... )
unprototyped-fn-nested-composite.c:37:20:    got int ( * )( ... )
unprototyped-fn-nested-composite.c:54:16: warning: incorrect type in return expression (incompatible argument 1 (different base types))
unprototyped-fn-nested-composite.c:54:16:    expected double ( * )( ... )
unprototyped-fn-nested-composite.c:54:16:    got double ( * )( ... )
unprototyped-fn-nested-composite.c:60:30: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-nested-composite.c:60:30:    expected double ( *bad )( ... )
unprototyped-fn-nested-composite.c:60:30:    got double ( *cb )( ... )
unprototyped-fn-nested-composite.c:63:11: error: not enough arguments for function cb
unprototyped-fn-nested-composite.c:68:29: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-nested-composite.c:68:29:    expected double ( *b1 )( ... )
unprototyped-fn-nested-composite.c:68:29:    got double ( *extern [addressable] [toplevel] fp )( ... )
unprototyped-fn-nested-composite.c:69:32: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-nested-composite.c:69:32:    expected double ( *b2 )( ... )
unprototyped-fn-nested-composite.c:69:32:    got double ( * )( ... )
unprototyped-fn-nested-composite.c:70:34: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-nested-composite.c:70:34:    expected double ( *b3 )( ... )
unprototyped-fn-nested-composite.c:70:34:    got double ( * )( ... )
unprototyped-fn-nested-composite.c:71:39: warning: incorrect type in initializer (incompatible argument 1 (incompatible argument 1 (different base types)))
unprototyped-fn-nested-composite.c:71:39:    expected void ( *b4 )( ... )
unprototyped-fn-nested-composite.c:71:39:    got void ( * )( ... )
unprototyped-fn-nested-composite.c:72:60: warning: incorrect type in initializer (incompatible argument 1 (incompatible argument 1 (different base types)))
unprototyped-fn-nested-composite.c:72:60:    expected void ( *b5a )( ... )
unprototyped-fn-nested-composite.c:72:60:    got void ( * )( ... )
unprototyped-fn-nested-composite.c:73:60: warning: incorrect type in initializer (incompatible argument 2 (incompatible argument 1 (different base types)))
unprototyped-fn-nested-composite.c:73:60:    expected void ( *b5b )( ... )
unprototyped-fn-nested-composite.c:73:60:    got void ( * )( ... )
unprototyped-fn-nested-composite.c:74:79: warning: incorrect type in initializer (incompatible argument 1 (incompatible argument 1 (different base types)))
unprototyped-fn-nested-composite.c:74:79:    expected void ( *b6 )( ... )
unprototyped-fn-nested-composite.c:74:79:    got void ( * )( ... )
unprototyped-fn-nested-composite.c:75:29: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-nested-composite.c:75:29:    expected double ( *b7 )( ... )
unprototyped-fn-nested-composite.c:75:29:    got double ( *extern [addressable] [toplevel] [usertype] td_fp )( ... )
unprototyped-fn-nested-composite.c:82:11: error: not enough arguments for function fp
unprototyped-fn-nested-composite.c:84:16: error: not enough arguments for function <noident>
 * check-error-end
 */
