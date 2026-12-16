struct fbox {
	int a[4];
	float f;
	double d;
	_Float128 q;
};

float ret_float(int c)
{
	struct fbox b = {};

	if (c)
		b.a[0] = 1;
	return b.f;
}

double ret_double(int c)
{
	struct fbox b = {};

	if (c)
		b.a[0] = 1;
	return b.d;
}

_Float128 ret_q(int c)
{
	struct fbox b = {};

	if (c)
		b.a[0] = 1;
	return b.q;
}

double ret_copy_double(int c)
{
	struct fbox a = {};
	struct fbox b = a;

	if (c)
		b.a[0] = 1;
	return b.d;
}

int ret_int(int c)
{
	struct fbox b = {};

	if (c)
		b.a[0] = 1;
	return b.a[1];
}

union Uzero {
	int i;
	float f;
};

struct Outer_zero {
	int pad;
	union Uzero u;
};

struct FWrap {
	float f;
};

struct DWrap {
	double d;
};

float test_union_zero(void)
{
	union Uzero u = {};

	return u.f + 1.0f;
}

double test_subload_zero(void)
{
	struct Outer_zero o = {};

	return (double)o.u.f + 1.0;
}

float test_wrap_zero(void)
{
	struct FWrap w = (struct FWrap){};

	return w.f + 1.0f;
}

double test_dwrap_zero(void)
{
	struct DWrap w = (struct DWrap){};

	return w.d + 1.0;
}

/*
 * check-name: zero-store-float
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define float @ret_float(
 * check-output-contains: load float,
 * check-output-contains: define double @ret_double(
 * check-output-pattern(2): load double,
 * check-output-contains: define fp128 @ret_q(
 * check-output-contains: load fp128,
 * check-output-contains: define double @ret_copy_double(
 * check-output-contains: define i32 @ret_int(
 * check-output-contains: ret i32 0$
 * check-output-contains: define float @test_union_zero(
 * check-output-contains: define double @test_subload_zero(
 * check-output-contains: define float @test_wrap_zero(
 * check-output-contains: extractvalue %struct\\.FWrap
 * check-output-contains: define double @test_dwrap_zero(
 * check-output-contains: extractvalue %struct\\.DWrap
 */
