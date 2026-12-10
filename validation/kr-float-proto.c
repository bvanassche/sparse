/*
 * Per C11 6.7.6.3p15 & 6.5.2.2p6, a K&R 'float' parameter promotes to 'double'
 * for function-type compatibility while retaining sizeof(x) == sizeof(float)
 * inside the function body (C11 6.9.1p7/p10).
 */
typedef float myfloat;

int f_before_ok(double);
int f_before_ok(x)
	float x;
{
	_Static_assert(sizeof(x) == sizeof(float), "K&R float keeps float size");
	return (int)x;
}

int f_before_td_ok(double);
int f_before_td_ok(x)
	myfloat x;
{
	_Static_assert(sizeof(x) == sizeof(float), "K&R typedef float size");
	return (int)x;
}

int f_before_const_ok(double);
int f_before_const_ok(x)
	const float x;
{
	_Static_assert(sizeof(x) == sizeof(float), "K&R const float size");
	return (int)x;
}

int f_before_bad(float);
int f_before_bad(x)
	float x;
{
	return (int)x;
}

int f_kr(x)
	float x;
{
	_Static_assert(sizeof(x) == sizeof(float), "K&R body float size");
	return (int)x;
}

int (*fp_ok)(double) = f_kr;
int (*fp_bad)(float) = f_kr;

int f_kr_dbl(x)
	double x;
{
	return (int)x;
}

int cmp_kr_float_dbl(void)
{
	return f_kr == f_kr_dbl;
}

int (*sel_kr_float_dbl(int c))(double)
{
	return c ? f_kr : f_kr_dbl;
}

int f_after_ok(x)
	float x;
{
	return (int)x;
}
int f_after_ok(double);

int f_after_td_ok(x)
	myfloat x;
{
	return (int)x;
}
int f_after_td_ok(double);

int f_after_const_ok(x)
	const float x;
{
	return (int)x;
}
int f_after_const_ok(double);

int f_after_bad(x)
	float x;
{
	return (int)x;
}
int f_after_bad(float);

/*
 * check-name: kr-float-proto
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
kr-float-proto.c:10:9: warning: non-ANSI definition of function 'f_before_ok'
kr-float-proto.c:18:9: warning: non-ANSI definition of function 'f_before_td_ok'
kr-float-proto.c:26:9: warning: non-ANSI definition of function 'f_before_const_ok'
kr-float-proto.c:34:9: warning: non-ANSI definition of function 'f_before_bad'
kr-float-proto.c:40:9: warning: non-ANSI definition of function 'f_kr'
kr-float-proto.c:50:9: warning: non-ANSI definition of function 'f_kr_dbl'
kr-float-proto.c:66:9: warning: non-ANSI definition of function 'f_after_ok'
kr-float-proto.c:73:9: warning: non-ANSI definition of function 'f_after_td_ok'
kr-float-proto.c:80:9: warning: non-ANSI definition of function 'f_after_const_ok'
kr-float-proto.c:87:9: warning: non-ANSI definition of function 'f_after_bad'
kr-float-proto.c:33:5: error: symbol 'f_before_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-float-proto.c:33:5:    int extern [addressable] [signed] [toplevel] f_before_bad( ... )
kr-float-proto.c:32:5: note: previously declared as:
kr-float-proto.c:32:5:    int extern [addressable] [signed] [toplevel] f_before_bad( ... )
kr-float-proto.c:47:24: warning: incorrect type in initializer (incompatible argument 1 (different type sizes))
kr-float-proto.c:47:24:    expected int ( *[addressable] [toplevel] fp_bad )( ... )
kr-float-proto.c:47:24:    got int ( * )( ... )
kr-float-proto.c:91:5: error: symbol 'f_after_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-float-proto.c:91:5:    int extern [addressable] [signed] [toplevel] f_after_bad( ... )
kr-float-proto.c:86:5: note: previously declared as:
kr-float-proto.c:86:5:    int extern [addressable] [signed] [toplevel] f_after_bad( ... )
 * check-error-end
 */
