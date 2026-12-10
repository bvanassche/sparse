/*
 * Per C11 6.7.6.3p15, 6.5.2.2p6, and 6.9.1p10, K&R parameters of narrow
 * integer types (char, short, _Bool) promote to 'int' for prototype
 * compatibility and calls while retaining their declared types inside the
 * function body (sizeof, _Generic, and address-of).
 */
typedef short myshort;

int f_sc_ok(int);
int f_sc_ok(x)
	signed char x;
{
	signed char *p = &x;

	_Static_assert(sizeof(x) == 1, "K&R signed char keeps size 1");
	_Static_assert(_Generic(x, signed char: 1, int: 0) == 1,
		       "K&R signed char keeps type");
	(void)p;
	return x;
}

int f_uc_ok(int);
int f_uc_ok(x)
	unsigned char x;
{
	unsigned char *p = &x;

	_Static_assert(sizeof(x) == 1, "K&R unsigned char keeps size 1");
	_Static_assert(_Generic(x, unsigned char: 1, int: 0) == 1,
		       "K&R unsigned char keeps type");
	(void)p;
	return x;
}

int f_sh_ok(int);
int f_sh_ok(x)
	short x;
{
	short *p = &x;

	_Static_assert(sizeof(x) == sizeof(short), "K&R short keeps size");
	_Static_assert(_Generic(x, short: 1, int: 0) == 1,
		       "K&R short keeps type");
	(void)p;
	return x;
}

int f_ush_ok(int);
int f_ush_ok(x)
	unsigned short x;
{
	unsigned short *p = &x;

	_Static_assert(sizeof(x) == sizeof(unsigned short),
		       "K&R unsigned short keeps size");
	_Static_assert(_Generic(x, unsigned short: 1, int: 0) == 1,
		       "K&R unsigned short keeps type");
	(void)p;
	return x;
}

int f_td_const_ok(int);
int f_td_const_ok(x)
	const myshort x;
{
	const short *p = &x;

	_Static_assert(sizeof(x) == sizeof(short),
		       "K&R const typedef short keeps size");
	_Static_assert(_Generic(x, short: 1, int: 0) == 1,
		       "K&R const typedef short keeps type");
	(void)p;
	return x;
}

int f_bool_ok(int);
int f_bool_ok(x)
	_Bool x;
{
	_Bool *p = &x;

	_Static_assert(sizeof(x) == sizeof(_Bool), "K&R _Bool keeps size");
	_Static_assert(_Generic(x, _Bool: 1, int: 0) == 1,
		       "K&R _Bool keeps type");
	(void)p;
	return x;
}

int f_sc_bad(signed char);
int f_sc_bad(x) signed char x; { return x; }

int f_sh_bad(short);
int f_sh_bad(x) short x; { return x; }

int f_bool_bad(_Bool);
int f_bool_bad(x) _Bool x; { return x; }

int f_kr_sh(x)
	short x;
{
	_Static_assert(sizeof(x) == sizeof(short), "K&R body short size");
	return x;
}

int (*fp_ok)(int) = f_kr_sh;
int (*fp_bad)(short) = f_kr_sh;

int call_promoted(void)
{
	return f_sc_ok(0x105) + f_sh_ok(100000) + f_bool_ok(2);
}

/*
 * check-name: kr-narrow-int-body
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-narrow-int-body.c:90:5: error: symbol 'f_sc_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-narrow-int-body.c:90:5:    int extern [addressable] [signed] [toplevel] f_sc_bad( ... )
kr-narrow-int-body.c:89:5: note: previously declared as:
kr-narrow-int-body.c:89:5:    int extern [addressable] [signed] [toplevel] f_sc_bad( ... )
kr-narrow-int-body.c:93:5: error: symbol 'f_sh_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-narrow-int-body.c:93:5:    int extern [addressable] [signed] [toplevel] f_sh_bad( ... )
kr-narrow-int-body.c:92:5: note: previously declared as:
kr-narrow-int-body.c:92:5:    int extern [addressable] [signed] [toplevel] f_sh_bad( ... )
kr-narrow-int-body.c:96:5: error: symbol 'f_bool_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-narrow-int-body.c:96:5:    int extern [addressable] [signed] [toplevel] f_bool_bad( ... )
kr-narrow-int-body.c:95:5: note: previously declared as:
kr-narrow-int-body.c:95:5:    int extern [addressable] [signed] [toplevel] f_bool_bad( ... )
kr-narrow-int-body.c:106:24: warning: incorrect type in initializer (incompatible argument 1 (different type sizes))
kr-narrow-int-body.c:106:24:    expected int ( *[addressable] [toplevel] fp_bad )( ... )
kr-narrow-int-body.c:106:24:    got int ( * )( ... )
 * check-error-end
 */
