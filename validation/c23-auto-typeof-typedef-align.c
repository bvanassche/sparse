typedef long long __attribute__((aligned(4))) a4;
typedef long long __attribute__((aligned(16))) a16;

a4 x4;
const a4 cx4;
a16 x16;
a4 arr4[2];
a4 arr2d[2][3];
a4 *p4;

struct S4 {
	char c;
	a4 m;
} s4;

struct __attribute__((packed)) P4 {
	char c;
	a4 m;
	a4 am[2];
} sp4;

static_assert(_Alignof(typeof(x4)) == 4, "typeof(x4)");
static_assert(_Alignof(typeof_unqual(cx4)) == 4, "typeof_unqual(cx4)");
static_assert(_Alignof(typeof(x16)) == 16, "typeof(x16)");
static_assert(_Alignof(typeof(s4.m)) == 4, "typeof(s4.m)");
static_assert(_Alignof(typeof(sp4.m)) == 4, "typeof(sp4.m)");
static_assert(_Alignof(typeof(arr4[0])) == 4, "typeof(arr4[0])");
static_assert(_Alignof(typeof(arr2d[0][0])) == 4, "typeof(arr2d[0][0])");
static_assert(_Alignof(typeof(*p4)) == 4, "typeof(*p4)");
static_assert(_Alignof(typeof(typeof(x4))) == 4, "typeof(typeof(x4))");
static_assert(_Alignof(arr4[0]) == 4, "_Alignof(arr4[0])");
static_assert(_Alignof(sp4.am[0]) == 4, "_Alignof(sp4.am[0])");

static void fn_param(a4 a[2])
{
	auto y4 = x4;
	auto cy4 = cx4;
	auto y16 = x16;
	auto ym = s4.m;
	auto ypm = sp4.m;
	auto yel = arr4[0];
	auto y2d = arr2d[0][0];
	auto yp = arr4;
	auto ap = a[0];

	static_assert(_Alignof(y4) == 4, "auto y4");
	static_assert(_Alignof(cy4) == 4, "auto cy4 strips const keeps align 4");
	static_assert(_Alignof(y16) == 16, "auto y16");
	static_assert(_Alignof(ym) == 4, "auto s4.m");
	static_assert(_Alignof(ypm) == 4, "auto packed sp4.m");
	static_assert(_Alignof(yel) == 4, "auto arr4[0]");
	static_assert(_Alignof(y2d) == 4, "auto arr2d[0][0]");
	static_assert(_Alignof(*yp) == 4, "auto *yp");
	static_assert(_Alignof(a[0]) == 4, "param a[0]");
	static_assert(_Alignof(typeof(a[0])) == 4, "typeof param a[0]");
	static_assert(_Alignof(ap) == 4, "auto param a[0]");
}

/*
 * check-name: c23-auto-typeof-typedef-align
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
