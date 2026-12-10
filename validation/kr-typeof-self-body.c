/*
 * Inside a K&R or unprototyped function definition body, decl->visible_same
 * must already be linked before statement_list() parses the body so parse-time
 * typeof(f), typeof(typeof(f)), _Static_assert(_Generic(...)), and enum
 * __builtin_types_compatible_p(typeof(f), ...) inherit the visible composite
 * prototype.
 */
int f1(double);
int f1(x)
	float x;
{
	typeof(typeof(f1)) *p = f1;
	return x > 0 ? p(x - 1) : 0;
}

int f2(double);
int f2(x)
	float x;
{
	typeof(f2) *p = f2;
	_Static_assert(_Generic(p, int (*)(double): 1, default: 0) == 1,
		       "f2 typeof matches int (*)(double)");
	_Static_assert(_Generic(p, int (*)(int): 1, default: 0) == 0,
		       "f2 typeof must not be unprototyped");
	return x > 0 ? p(x - 1) : 0;
}

int f_enum(double);
int f_enum(x)
	float x;
{
	enum {
		E_OK = __builtin_types_compatible_p(typeof(f_enum), int(double)),
		E_BAD = __builtin_types_compatible_p(typeof(f_enum), int(int)),
	};
	_Static_assert(E_OK == 1, "f_enum typeof matches int(double)");
	_Static_assert(E_BAD == 0, "f_enum typeof must not match int(int)");
	return E_OK;
}

int (*f_ret2())(int);
int (*f_ret2(double))();
int (*f_ret2(x))()
	float x;
{
	typeof(f_ret2) *p = f_ret2;
	enum {
		E_OK = __builtin_types_compatible_p(typeof(f_ret2),
						    int (*(double))(int)),
		E_BAD_ARG = __builtin_types_compatible_p(typeof(f_ret2),
							 int (*(int))(int)),
		E_BAD_RET = __builtin_types_compatible_p(typeof(f_ret2),
							 int (*(double))(int, int)),
	};
	_Static_assert(E_OK == 1, "f_ret2 composite prototype");
	_Static_assert(E_BAD_ARG == 0, "f_ret2 composite arg");
	_Static_assert(E_BAD_RET == 0, "f_ret2 composite ret");
	return x > 0 ? p(x - 1) : (void *)0;
}

int (*f_ret4())(int);
int (*f_ret4(void))();
int (*f_ret4())()
{
	typeof(typeof(f_ret4)) *p = f_ret4;
	enum {
		E_OK = __builtin_types_compatible_p(typeof(f_ret4),
						    int (*(void))(int)),
		E_BAD_ARG = __builtin_types_compatible_p(typeof(f_ret4),
							 int (*(int))(int)),
		E_BAD_RET = __builtin_types_compatible_p(typeof(f_ret4),
							 int (*(void))(int, int)),
	};
	_Static_assert(E_OK == 1, "f_ret4 composite prototype");
	_Static_assert(E_BAD_ARG == 0, "f_ret4 composite arg");
	_Static_assert(E_BAD_RET == 0, "f_ret4 composite ret");
	return 0 ? p() : (void *)0;
}

int f_kr_rec(double);
int f_kr_rec(x)
	float x;
{
	return x > 0 ? f_kr_rec(x - 1) : 0;
}

int f_nonkr_rec(double);
int f_nonkr_rec(double x)
{
	typeof(typeof(f_nonkr_rec)) *p = f_nonkr_rec;
	_Static_assert(_Generic(p, int (*)(double): 1, default: 0) == 1,
		       "non-K&R recursive typeof");
	return x > 0 ? p(x - 1) : 0;
}

/* Without a visible prior prototype, typeof(f) in the body stays unprototyped. */
int f_no_proto(x)
	float x;
{
	enum {
		E_COMPAT = __builtin_types_compatible_p(typeof(f_no_proto),
							int(int)),
	};
	_Static_assert(E_COMPAT == 1, "unprototyped K&R body stays unprototyped");
	return (int)x;
}

/* Out-of-scope block prototype must not leak into body typeof(f). */
void scope_helper(void)
{
	int f_scoped(double);
	(void)f_scoped;
}

int f_scoped(x)
	float x;
{
	enum {
		E_COMPAT = __builtin_types_compatible_p(typeof(f_scoped),
							int(int)),
	};
	_Static_assert(E_COMPAT == 1, "out-of-scope proto does not leak");
	return (int)x;
}

/*
 * check-name: kr-typeof-self-body
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-strict-prototypes -Wno-old-style-definition $file
 */
