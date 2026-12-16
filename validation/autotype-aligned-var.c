typedef long long __attribute__((aligned(4))) a4;
typedef long long __attribute__((aligned(16))) a16;

long long x4 __attribute__((aligned(4)));
long long x16 __attribute__((aligned(16)));
struct S {
	char c;
	long long vm __attribute__((aligned(16)));
} s;

a4 tv4_ov16 __attribute__((aligned(16)));
a16 tv16_red4 __attribute__((aligned(4)));

static void test_fn(void)
{
	__auto_type z4 = x4;
	__auto_type z16 = x16;
	__auto_type zm = s.vm;
	__auto_type z_ov = tv4_ov16;
	__auto_type z_red = tv16_red4;

	static_assert(_Alignof(z4) == _Alignof(long long), "autotype drops decl aligned(4)");
	static_assert(_Alignof(z16) == _Alignof(long long), "autotype drops decl aligned(16)");
	static_assert(_Alignof(zm) == _Alignof(long long), "autotype drops member aligned(16)");
	static_assert(!__builtin_has_attribute(z4, aligned), "no aligned attr on z4");
	static_assert(!__builtin_has_attribute(z16, aligned), "no aligned attr on z16");
	static_assert(_Alignof(z_ov) == 4, "autotype preserves typedef a4 only");
	static_assert(_Alignof(z_red) == 16, "autotype preserves typedef a16 only");

	auto az4 = x4;
	auto az16 = x16;
	auto azm = s.vm;
	auto az_ov = tv4_ov16;
	auto az_red = tv16_red4;

	static_assert(_Alignof(az4) == _Alignof(long long), "c23 auto drops decl aligned(4)");
	static_assert(_Alignof(az16) == _Alignof(long long), "c23 auto drops decl aligned(16)");
	static_assert(_Alignof(azm) == _Alignof(long long), "c23 auto drops member aligned(16)");
	static_assert(_Alignof(az_ov) == 4, "c23 auto preserves typedef a4");
	static_assert(_Alignof(az_red) == 16, "c23 auto preserves typedef a16");
}

/*
 * check-name: autotype-aligned-var
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
