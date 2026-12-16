typedef _Float128 A4[4] __attribute__((aligned(4)));
typedef A4 B8 __attribute__((aligned(8)));
typedef A4 B2 __attribute__((aligned(2)));
typedef const A4 CA4;

struct S {
	char c;
	A4 m[2];
	A4 a1;
};

struct SB {
	char c;
	B8 mb8[2];
	B2 mb2[2];
};

typedef A4 (*PA4)[2];

static A4 m2[2], n2[2];
static A4 __attribute__((aligned(2))) y2[2];
static A4 x2[2] [[gnu::aligned(2)]];
static A4 (x8[2] [[gnu::aligned(8)]])[3];
static typeof(A4) mt[2];
static CA4 cm[2];

void fn(A4 p[2])
{
	auto row = ((struct S *)0)->m[0];
	auto prow = p[0];

	_Static_assert(sizeof(row) == sizeof(void *), "row decayed");
	_Static_assert(_Alignof(typeof(*row)) == 16, "row elem");
	_Static_assert(_Alignof(typeof(*prow)) == 16, "prow elem");
	_Static_assert(_Alignof(typeof(((struct S *)0)->m[0])) == 4, "expr m[0]");
	_Static_assert(_Alignof(typeof(p[0])) == 4, "param p[0]");
}

typedef A4 A4_8[2] __attribute__((aligned(8)));
static A4_8 m3[3];
static typeof(((struct S *)0)->a1) mt_a1[2];
static typeof(((struct S *)0)->m[0]) mt_m0[2];

_Static_assert(_Alignof(m3) == 8 && _Alignof(m3[0]) == 8 &&
	       _Alignof(m3[0][0]) == 4 && _Alignof(m3[0][0][0]) == 16, "m3");
_Static_assert(_Alignof(mt_a1) == 4 && _Alignof(mt_a1[0]) == 4 &&
	       _Alignof(mt_a1[0][0]) == 16, "mt_a1");
_Static_assert(_Alignof(mt_m0) == 4 && _Alignof(mt_m0[0]) == 4 &&
	       _Alignof(mt_m0[0][0]) == 16, "mt_m0");

_Static_assert(_Alignof(A4) == 4, "A4");
_Static_assert(_Alignof(struct S) == 4, "struct S");
_Static_assert(__builtin_offsetof(struct S, m) == 4, "offsetof m");
_Static_assert(__builtin_offsetof(struct S, a1) == 132, "offsetof a1");
_Static_assert(_Alignof(((struct S *)0)->m) == 4, "S.m");
_Static_assert(_Alignof(((struct S *)0)->m[0]) == 4, "S.m[0]");
_Static_assert(_Alignof(((struct S *)0)->m[0][0]) == 16, "S.m[0][0]");
_Static_assert(_Alignof(m2) == 4 && _Alignof(m2[0]) == 4 &&
	       _Alignof(m2[0][0]) == 16, "m2");
_Static_assert(_Alignof(n2) == 4 && _Alignof(n2[0]) == 4 &&
	       _Alignof(n2[0][0]) == 16, "n2");
_Static_assert(_Alignof(y2) == 2 && _Alignof(y2[0]) == 4, "y2");
_Static_assert(_Alignof(x2) == 2 && _Alignof(x2[0]) == 4, "x2");
_Static_assert(_Alignof(x8) == 8 && _Alignof(x8[0]) == 4 &&
	       _Alignof(x8[0][0]) == 4 && _Alignof(x8[0][0][0]) == 16, "x8");
_Static_assert(_Alignof(mt) == 4 && _Alignof(mt[0]) == 4 &&
	       _Alignof(mt[0][0]) == 16, "mt");
_Static_assert(_Alignof(cm) == 4 && _Alignof(cm[0]) == 4 &&
	       _Alignof(cm[0][0]) == 16, "cm");
_Static_assert(_Alignof(struct SB) == 8, "SB");
_Static_assert(__builtin_offsetof(struct SB, mb8) == 8, "mb8 off");
_Static_assert(__builtin_offsetof(struct SB, mb2) == 136, "mb2 off");
_Static_assert(_Alignof(((struct SB *)0)->mb8) == 8 &&
	       _Alignof(((struct SB *)0)->mb8[0]) == 8 &&
	       _Alignof(((struct SB *)0)->mb8[0][0]) == 16, "SB.mb8");
_Static_assert(_Alignof(((struct SB *)0)->mb2) == 2 &&
	       _Alignof(((struct SB *)0)->mb2[0]) == 2 &&
	       _Alignof(((struct SB *)0)->mb2[0][0]) == 16, "SB.mb2");
_Static_assert(_Alignof(*(PA4)0) == 4 && _Alignof((*(PA4)0)[0]) == 4 &&
	       _Alignof((*(PA4)0)[0][0]) == 16, "PA4");

struct FwdDefer;
typedef typeof(((struct FwdDefer *)0)->a1) DeferA4;
typedef DeferA4 DeferB8 __attribute__((aligned(8)));
typedef DeferA4 DeferB2 __attribute__((aligned(2)));
struct FwdDefer {
	A4 a1;
};

static DeferB8 df8[2];
static DeferB2 df2[2];

_Static_assert(_Alignof(DeferA4) == 4, "DeferA4");
_Static_assert(_Alignof(DeferB8) == 8, "DeferB8");
_Static_assert(_Alignof(DeferB2) == 2, "DeferB2");
_Static_assert(_Alignof(df8) == 8 && _Alignof(df8[0]) == 8 &&
	       _Alignof(df8[0][0]) == 16, "df8");
_Static_assert(_Alignof(df2) == 2 && _Alignof(df2[0]) == 2 &&
	       _Alignof(df2[0][0]) == 16, "df2");

/*
 * check-name: typedef-aligned-array-elem
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
