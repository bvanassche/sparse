/*
 * An unprototyped redeclaration of a visible prototyped function forms a
 * composite type with the prototype (C11 6.2.7p4), so:
 *  - incompatible function-pointer initialization is still diagnosed,
 *  - compatible function-pointer initialization is accepted,
 *  - typedef unprototyped function types are not mutated for other symbols,
 *  - incompatible unprototyped redeclarations still report errors,
 *  - out-of-scope block-scope prototypes are NOT recovered,
 *  - prior prototypes hidden by an intervening ordinary-namespace declaration
 *    are NOT inherited.
 */
double direct_proto(double);
double direct_proto();

double (*fp_ok1)(double) = direct_proto;
double (*fp_ok2)() = direct_proto;
double (*fp_bad)(int) = direct_proto;

typedef double unproto_fn();
double td_fn(double);
unproto_fn td_fn;
unproto_fn other_td_fn;

double (*fp_td_bad)(int) = td_fn;
double (*fp_other_ok)(int) = other_td_fn;

int incomp_char(char);
int incomp_char();
int (*fp_incomp_char)(int) = incomp_char;

int incomp_float(float);
int incomp_float();
int (*fp_incomp_float)(double) = incomp_float;

int incomp_va(int, ...);
int incomp_va();
int (*fp_incomp_va)(int) = incomp_va;

void other_fn(void)
{
	extern double blk_only(double);
	(void)blk_only;
}
double blk_only();
double (*fp_blk_ok)(int) = blk_only;

void same_block_fn(void)
{
	extern double sb_f(double);
	extern double sb_f();
	double (*fp_sb_bad)(int) = sb_f;
	(void)fp_sb_bad;
}

void enclosing_fn(void)
{
	extern double enc_f(double);
	{
		extern double enc_f();
		double (*fp_enc_bad)(int) = enc_f;
		(void)fp_enc_bad;
	}
}

void nested_fn(void)
{
	extern double nest_f(double);
	void inner(void)
	{
		extern double nest_f();
		double (*fp_nest_bad)(int) = nest_f;
		(void)fp_nest_bad;
	}
	inner();
}

double nsh_f(double);
void test_non_shadow(void)
{
	extern double nsh_f();
	{
		extern double nsh_f();
		double (*fp_nsh_bad)(int) = nsh_f;
		(void)fp_nsh_bad;
	}
}

double sh_obj(double);
void test_sh_obj(void)
{
	int sh_obj = 0;
	(void)sh_obj;
	{
		extern double sh_obj();
		double (*fp0)(void) = sh_obj;
		double (*fp1)(int) = sh_obj;
		(void)fp0;
		(void)fp1;
		sh_obj();
	}
}

double sh_enum(double);
void test_sh_enum(void)
{
	enum { sh_enum = 1 };
	{
		extern double sh_enum();
		double (*fp0)(void) = sh_enum;
		double (*fp1)(int) = sh_enum;
		(void)fp0;
		(void)fp1;
		sh_enum();
	}
}

double sh_mid(double);
void test_sh_mid(void)
{
	extern double sh_mid();
	(void)sh_mid;
	{
		int sh_mid = 0;
		(void)sh_mid;
		{
			extern double sh_mid();
			double (*fp0)(void) = sh_mid;
			double (*fp1)(int) = sh_mid;
			(void)fp0;
			(void)fp1;
			sh_mid();
		}
	}
}

double sh_td(double);
void test_sh_td(void)
{
	typedef int sh_td;
	{
		extern double sh_td();
		double (*fp0)(void) = sh_td;
		double (*fp1)(int) = sh_td;
		(void)fp0;
		(void)fp1;
		sh_td();
	}
}

double sh_param(double);
void test_sh_param(int sh_param)
{
	(void)sh_param;
	{
		extern double sh_param();
		double (*fp0)(void) = sh_param;
		double (*fp1)(int) = sh_param;
		(void)fp0;
		(void)fp1;
		sh_param();
	}
}

double sh_for(double);
void test_sh_for(void)
{
	for (int sh_for = 0; sh_for < 1; sh_for++) {
		extern double sh_for();
		double (*fp0)(void) = sh_for;
		double (*fp1)(int) = sh_for;
		(void)fp0;
		(void)fp1;
		sh_for();
	}
}

double sh_reproto();
void test_sh_reproto(void)
{
	int sh_reproto = 0;
	(void)sh_reproto;
	{
		extern double sh_reproto(double);
		extern double sh_reproto();
		double (*fp_rp_bad)(int) = sh_reproto;
		(void)fp_rp_bad;
	}
}

/*
 * check-name: unprototyped-fn-composite
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
unprototyped-fn-composite.c:17:25: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-composite.c:17:25:    expected double ( *[addressable] [toplevel] fp_bad )( ... )
unprototyped-fn-composite.c:17:25:    got double ( * )( ... )
unprototyped-fn-composite.c:24:28: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-composite.c:24:28:    expected double ( *[addressable] [toplevel] fp_td_bad )( ... )
unprototyped-fn-composite.c:24:28:    got double ( * )( ... )
unprototyped-fn-composite.c:51:36: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-composite.c:51:36:    expected double ( *fp_sb_bad )( ... )
unprototyped-fn-composite.c:51:36:    got double ( * )( ... )
unprototyped-fn-composite.c:60:45: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-composite.c:60:45:    expected double ( *fp_enc_bad )( ... )
unprototyped-fn-composite.c:60:45:    got double ( * )( ... )
unprototyped-fn-composite.c:71:46: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-composite.c:71:46:    expected double ( *fp_nest_bad )( ... )
unprototyped-fn-composite.c:71:46:    got double ( * )( ... )
unprototyped-fn-composite.c:83:45: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-composite.c:83:45:    expected double ( *fp_nsh_bad )( ... )
unprototyped-fn-composite.c:83:45:    got double ( * )( ... )
unprototyped-fn-composite.c:185:44: warning: incorrect type in initializer (incompatible argument 1 (different base types))
unprototyped-fn-composite.c:185:44:    expected double ( *fp_rp_bad )( ... )
unprototyped-fn-composite.c:185:44:    got double ( * )( ... )
unprototyped-fn-composite.c:28:5: error: symbol 'incomp_char' redeclared with different type (incompatible argument 1 (default argument promotion)):
unprototyped-fn-composite.c:28:5:    int extern [addressable] [signed] [toplevel] incomp_char( ... )
unprototyped-fn-composite.c:27:5: note: previously declared as:
unprototyped-fn-composite.c:27:5:    int extern [addressable] [signed] [toplevel] incomp_char( ... )
unprototyped-fn-composite.c:32:5: error: symbol 'incomp_float' redeclared with different type (incompatible argument 1 (default argument promotion)):
unprototyped-fn-composite.c:32:5:    int extern [addressable] [signed] [toplevel] incomp_float( ... )
unprototyped-fn-composite.c:31:5: note: previously declared as:
unprototyped-fn-composite.c:31:5:    int extern [addressable] [signed] [toplevel] incomp_float( ... )
unprototyped-fn-composite.c:36:5: error: symbol 'incomp_va' redeclared with different type (incompatible variadic arguments):
unprototyped-fn-composite.c:36:5:    int extern [addressable] [signed] [toplevel] incomp_va( ... )
unprototyped-fn-composite.c:35:5: note: previously declared as:
unprototyped-fn-composite.c:35:5:    int extern [addressable] [signed] [toplevel] incomp_va( ... )
 * check-error-end
 */
