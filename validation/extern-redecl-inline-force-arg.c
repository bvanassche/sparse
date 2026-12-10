/*
 * Redeclared inline functions (and -include preamble inline functions) with
 * __force parameters must still degenerate arrays/functions and convert
 * arguments (including _Bool normalization and int -> double) without
 * emitting spurious type/address-space/bitwise/nocast/context warnings.
 */
#define __user __attribute__((address_space(1)))
typedef unsigned short __attribute__((bitwise)) be16;
typedef int __attribute__((bitwise)) be32;

void lock(void) __attribute__((context(0, 1)));
void unlock(void) __attribute__((context(1, 0)));

static inline _Bool f_bool(_Bool __attribute__((force)) b)
{
	return b;
}
static inline _Bool f_bool(_Bool __attribute__((force)) b);

void call_ctx(void)
{
	lock();
	if (f_bool(2))
		unlock();
}

void call_ctx_bitwise(be32 v, be16 w, int __user *u)
{
	if (f_bool(v) && f_bool(~w) && f_bool(u)) {
		lock();
		unlock();
	}
}

static inline int f_arr(int * __attribute__((force)) p)
{
	return p[0];
}
static inline int f_arr(int * __attribute__((force)) p);

int call_arr(void)
{
	int a[4] = { 1, 2, 3, 4 };
	return f_arr(a);
}

static inline double f_dbl(double __attribute__((force)) d)
{
	return d + 1.0;
}
static inline double f_dbl(double __attribute__((force)) d);

double call_dbl(int v)
{
	return f_dbl(v);
}

static inline long ptr_err(const void __attribute__((force)) *ptr)
{
	return (long)ptr;
}
static inline long ptr_err(const void __attribute__((force)) *ptr);

long call_ptr_err(int __user *p)
{
	return ptr_err(p);
}

/*
 * check-name: extern-redecl-inline-force-arg
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: scvtf\\.64
 * check-output-excludes: load\\.128
 */
