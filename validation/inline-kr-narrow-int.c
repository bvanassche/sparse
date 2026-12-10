/*
 * Inlining a K&R function with a narrow integer parameter (char, short, _Bool)
 * must not emit duplicate/unsilenceable -Wnocast warnings or false
 * -Wcast-truncate warnings on the promoted int -> declared parameter entry
 * conversion, while preserving the declared parameter type inside the body.
 */
#define __force __attribute__((force))
typedef short __attribute__((nocast)) ncs;
typedef signed char __attribute__((nocast)) ncc;
typedef _Bool __attribute__((nocast)) ncb;

int kr_ncs(x)
	ncs x;
{
	return 0;
}

static inline int inl_kr_ncs(x)
	ncs x;
{
	_Static_assert(sizeof(x) == sizeof(short), "inl_kr_ncs sizeof");
	return 0;
}

static inline int inl_kr_vncs(x)
	volatile ncs x;
{
	return (__force int)x;
}

static inline int inl_kr_ncc(x)
	ncc x;
{
	_Static_assert(sizeof(x) == 1, "inl_kr_ncc sizeof");
	return 0;
}

static inline int inl_kr_ncb(x)
	ncb x;
{
	_Static_assert(sizeof(x) == sizeof(_Bool), "inl_kr_ncb sizeof");
	return 0;
}

int f_kr(x)
	short x;
{
	return x;
}

static inline int inl_kr(x)
	short x;
{
	_Static_assert(sizeof(x) == sizeof(short), "inl_kr sizeof");
	_Static_assert(_Generic(x, short: 1, default: 0) == 1, "inl_kr type");
	return x;
}

static inline int inl_kr_with_proto(int x);
static inline int inl_kr_with_proto(x)
	short x;
{
	return x;
}

static inline int inl_kr_fwd(int x);
int call_fwd(void)
{
	return inl_kr_fwd(100000);
}
static inline int inl_kr_fwd(x)
	short x;
{
	return x;
}

static inline int inl_sc(x)
	signed char x;
{
	return x;
}

static inline int inl_uc(x)
	unsigned char x;
{
	return x;
}

static inline int inl_us(x)
	unsigned short x;
{
	return x;
}

static inline int inl_bool(x)
	_Bool x;
{
	_Static_assert(_Generic(x, _Bool: 1, default: 0) == 1, "inl_bool type");
	return x;
}

static inline short helper_short(void)
{
	return 0;
}

static inline int inl_kr_typeof(x)
	typeof(typeof(helper_short())) x;
{
	return x;
}

int test_all(int i, short s, signed char c, ncs ns)
{
	kr_ncs(s);
	kr_ncs((__force int)s);
	kr_ncs(i);
	kr_ncs(ns);

	inl_kr_ncs(s);
	inl_kr_ncs((__force int)s);
	inl_kr_ncs(i);
	inl_kr_ncs(ns);

	inl_kr_vncs((__force int)s);
	inl_kr_vncs(i);

	inl_kr_ncc(c);
	inl_kr_ncc((__force int)c);
	inl_kr_ncc(i);

	inl_kr_ncb(s);
	inl_kr_ncb((__force int)s);
	inl_kr_ncb(i);
	inl_kr_ncb(2);

	return f_kr(100000) + inl_kr(100000) + inl_kr_with_proto(100000) +
	       inl_sc(1000) + inl_uc(1000) + inl_us(100000) +
	       inl_bool(2) + inl_bool(i) + inl_kr_typeof(100000);
}

/*
 * check-name: inline-kr-narrow-int
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
inline-kr-narrow-int.c:115:16: warning: implicit cast to nocast type
inline-kr-narrow-int.c:118:16: warning: implicit cast to/from nocast type
inline-kr-narrow-int.c:120:20: warning: implicit cast to nocast type
inline-kr-narrow-int.c:123:20: warning: implicit cast to/from nocast type
inline-kr-narrow-int.c:128:20: warning: implicit cast to nocast type
inline-kr-narrow-int.c:132:20: warning: implicit cast to nocast type
 * check-error-end
 */
