/*
 * Context-dependent block-scope extern declarations inside inline functions
 * must participate in backward and forward duplicate/compatibility checks
 * once evaluated, while valid compatible cases remain error-free.
 */
double g1;
static inline void f1(void)
{
	int local = 1;
	extern typeof(local) g1;
	(void)g1;
}
void call1(void) { f1(); }

static inline void h1(void)
{
	int local = 1;
	extern typeof(local) g2;
	(void)g2;
}
double g2;
void call2(void) { h1(); }

static inline void h2(void)
{
	int local = 1;
	extern typeof(local) g3;
	(void)g3;
}
extern double g3;
void call3(void) { h2(); }

static inline void h3(void)
{
	int local = 1;
	extern typeof(local) g4;
}
void call4(void) { h3(); }
double g4;

double g5;
void f5(void)
{
	int local = 1;
	extern typeof(({ local; })) g5;
}

void h5(void)
{
	int local = 1;
	extern typeof(({ local; })) g6;
}
double g6;

static inline void r1(void)
{
	int a = 1;
	extern typeof(a) gr;
}
static inline void r2(void)
{
	double b = 1.0;
	extern typeof(b) gr;
}
void call_r(void)
{
	r2();
	r1();
}

/* Valid compatible cases and uncalled inline isolation */
extern int g_ok1;
static inline int fok1(void)
{
	int local = 1;
	extern typeof(local) g_ok1;
	return g_ok1;
}

static inline int hok2(void)
{
	int local = 1;
	extern typeof(local) g_ok2;
	return g_ok2;
}
extern int g_ok2;

static inline int fok3(void)
{
	int local = 1;
	extern typeof(local) g_ok3;
	return g_ok3;
}

double g_local_ok;
static inline int fok4(void)
{
	int local = 1;
	typeof(local) g_local_ok = 2;
	return g_local_ok;
}

double g_uncalled;
static inline void unused_inline_ctx(void)
{
	int local = 1;
	extern typeof(local) g_uncalled;
}

int call_valid(void)
{
	return fok1() + hok2() + fok3() + fok4();
}

/*
 * check-name: inline-ctx-dep-block-extern
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
inline-ctx-dep-block-extern.c:45:37: error: symbol 'g5' redeclared with different type (different base types):
inline-ctx-dep-block-extern.c:45:37:    int extern g5
inline-ctx-dep-block-extern.c:41:8: note: previously declared as:
inline-ctx-dep-block-extern.c:41:8:    double [addressable] [toplevel] g5
inline-ctx-dep-block-extern.c:53:8: error: symbol 'g6' redeclared with different type (different base types):
inline-ctx-dep-block-extern.c:53:8:    double [addressable] [toplevel] g6
inline-ctx-dep-block-extern.c:51:37: note: previously declared as:
inline-ctx-dep-block-extern.c:51:37:    int extern g6
inline-ctx-dep-block-extern.c:10:30: error: symbol 'g1' redeclared with different type (different base types):
inline-ctx-dep-block-extern.c:10:30:    int extern g1
inline-ctx-dep-block-extern.c:6:8: note: previously declared as:
inline-ctx-dep-block-extern.c:6:8:    double [addressable] [toplevel] g1
inline-ctx-dep-block-extern.c:21:8: error: symbol 'g2' redeclared with different type (different base types):
inline-ctx-dep-block-extern.c:21:8:    double [addressable] [toplevel] g2
inline-ctx-dep-block-extern.c:18:30: note: previously declared as:
inline-ctx-dep-block-extern.c:18:30:    int extern g2
inline-ctx-dep-block-extern.c:30:15: error: symbol 'g3' redeclared with different type (different base types):
inline-ctx-dep-block-extern.c:30:15:    double extern [addressable] [toplevel] g3
inline-ctx-dep-block-extern.c:27:30: note: previously declared as:
inline-ctx-dep-block-extern.c:27:30:    int extern g3
inline-ctx-dep-block-extern.c:39:8: error: symbol 'g4' redeclared with different type (different base types):
inline-ctx-dep-block-extern.c:39:8:    double [addressable] [toplevel] g4
inline-ctx-dep-block-extern.c:36:30: note: previously declared as:
inline-ctx-dep-block-extern.c:36:30:    int extern g4
inline-ctx-dep-block-extern.c:63:26: error: symbol 'gr' redeclared with different type (different base types):
inline-ctx-dep-block-extern.c:63:26:    double extern gr
inline-ctx-dep-block-extern.c:58:26: note: previously declared as:
inline-ctx-dep-block-extern.c:58:26:    int extern gr
 * check-error-end
 */
