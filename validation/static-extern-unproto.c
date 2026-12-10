/*
 * Per C11 6.2.2p4-p5 & 6.2.7p4, a file-scope or unshadowed block-scope
 * 'extern' (or plain function) declaration after a visible 'static'
 * declaration has internal linkage and forms the composite prototype.
 * A shadowed block-scope 'extern' retains external linkage and does not
 * link to the hidden 'static' declaration.
 */
static double f1(double);
extern double f1();

static double f2(double);
static double f3(double);
static double f4(double);

static int sdef(int);
extern int sdef(int x)
{
	return x;
}

static inline int sinl(int);
extern int sinl(int x)
{
	return x;
}

double (*fp1_ok)(double) = f1;
double (*fp1_bad)(int) = f1;

void test_f1(void)
{
	f1(1.0);
	f1();
}

void test_f2(void)
{
	extern double f2();
	double (*fp2_ok)(double) = f2;
	double (*fp2_bad)(int) = f2;
	(void)fp2_ok;
	(void)fp2_bad;
	f2(1.0);
	f2();
}

void test_f3(void)
{
	double f3();
	double (*fp3_bad)(int) = f3;
	(void)fp3_bad;
	f3(1.0);
	f3();
}

void test_f4_shadow(void)
{
	int f4 = 0;
	(void)f4;
	{
		extern double f4();
		double (*fp4_ok)(int) = f4;
		(void)fp4_ok;
		f4();
	}
}

/*
 * check-name: static-extern-unproto
 * check-command: sparse -std=gnu11 -Wno-decl -Wexternal-function-has-definition $file
 *
 * check-error-start
static-extern-unproto.c:28:26: warning: incorrect type in initializer (incompatible argument 1 (different base types))
static-extern-unproto.c:28:26:    expected double ( *[addressable] [toplevel] fp1_bad )( ... )
static-extern-unproto.c:28:26:    got double ( * )( ... )
static-extern-unproto.c:33:11: error: not enough arguments for function f1
static-extern-unproto.c:40:34: warning: incorrect type in initializer (incompatible argument 1 (different base types))
static-extern-unproto.c:40:34:    expected double ( *fp2_bad )( ... )
static-extern-unproto.c:40:34:    got double ( * )( ... )
static-extern-unproto.c:44:11: error: not enough arguments for function f2
static-extern-unproto.c:50:34: warning: incorrect type in initializer (incompatible argument 1 (different base types))
static-extern-unproto.c:50:34:    expected double ( *fp3_bad )( ... )
static-extern-unproto.c:50:34:    got double ( * )( ... )
static-extern-unproto.c:53:11: error: not enough arguments for function f3
 * check-error-end
 */
