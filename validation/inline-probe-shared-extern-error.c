extern float ex1;
static inline int f1(int x)
{
	__auto_type y = x;
	extern __typeof__(y) ex1;

	return ex1;
}

int test_if_probe(int n)
{
	if (f1(n))
		return 1;
	return 0;
}

int test_if_followup(int n)
{
	return f1(n);
}

extern float ex2;
static inline int f2(int x)
{
	__auto_type y = x;
	extern __typeof__(y) ex2;

	return ex2;
}

int test_bcp_and_live(int n)
{
	return __builtin_constant_p(f2(n)) + f2(n);
}

extern float ex3;
static inline int f3(int x)
{
	__auto_type y = x;
	extern __typeof__(y) ex3;

	return ex3;
}

unsigned long test_bos_arg1_probe(int n)
{
	char buf[8];

	return __builtin_object_size(buf, f3(n));
}

/*
 * check-name: inline-probe-shared-extern-error
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
inline-probe-shared-extern-error.c:5:30: error: symbol 'ex1' redeclared with different type (different base types):
inline-probe-shared-extern-error.c:5:30:    int extern ex1
inline-probe-shared-extern-error.c:1:14: note: previously declared as:
inline-probe-shared-extern-error.c:1:14:    float extern [addressable] [toplevel] ex1
inline-probe-shared-extern-error.c:26:30: error: symbol 'ex2' redeclared with different type (different base types):
inline-probe-shared-extern-error.c:26:30:    int extern ex2
inline-probe-shared-extern-error.c:22:14: note: previously declared as:
inline-probe-shared-extern-error.c:22:14:    float extern [addressable] [toplevel] ex2
inline-probe-shared-extern-error.c:40:30: error: symbol 'ex3' redeclared with different type (different base types):
inline-probe-shared-extern-error.c:40:30:    int extern ex3
inline-probe-shared-extern-error.c:36:14: note: previously declared as:
inline-probe-shared-extern-error.c:36:14:    float extern [addressable] [toplevel] ex3
 * check-error-end
 */
