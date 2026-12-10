/*
 * Inlining a K&R function with a __nocast float parameter must not emit a
 * duplicate or unsilenceable -Wnocast warning on the entry double -> float
 * narrowing conversion; only the call-site check against promoted 'double'
 * should diagnose.
 */
#define __force __attribute__((force))
typedef float __attribute__((nocast)) ncf;

int kr_ncf(x)
	ncf x;
{
	return 0;
}

static inline int inl_kr_ncf(x)
	ncf x;
{
	return 0;
}

static inline float inl_kr_vncf(x)
	volatile ncf x;
{
	return (__force float)x;
}

static inline int inl_kr_ncf_proto(double x);
static inline int inl_kr_ncf_proto(x)
	ncf x;
{
	return 0;
}

void test_calls(float f, double d, long double ld, ncf nf)
{
	kr_ncf(f);
	kr_ncf((__force double)f);
	kr_ncf(d);
	kr_ncf(ld);
	kr_ncf(nf);

	inl_kr_ncf(f);
	inl_kr_ncf((__force double)f);
	inl_kr_ncf(d);
	inl_kr_ncf(ld);
	inl_kr_ncf(nf);

	inl_kr_vncf((__force double)f);
	inl_kr_vncf(d);

	inl_kr_ncf_proto(d);
	inl_kr_ncf_proto(f);
}

/*
 * check-name: inline-kr-float-nocast
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
inline-kr-float-nocast.c:37:16: warning: implicit cast to nocast type
inline-kr-float-nocast.c:40:16: warning: implicit cast to nocast type
inline-kr-float-nocast.c:41:16: warning: implicit cast to/from nocast type
inline-kr-float-nocast.c:43:20: warning: implicit cast to nocast type
inline-kr-float-nocast.c:46:20: warning: implicit cast to nocast type
inline-kr-float-nocast.c:47:20: warning: implicit cast to/from nocast type
inline-kr-float-nocast.c:53:26: warning: implicit cast to nocast type
 * check-error-end
 */
