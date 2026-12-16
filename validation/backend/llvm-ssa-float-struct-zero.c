/*
 * SSA conversion must reject single-float-field structs when zero-initialized
 * via an integer PSEUDO_VAL store across multiple blocks so it never leaves
 * empty PHIs or non-dominating uses in LLVM IR.
 */
struct sf { float f; };
struct sd { double d; };
struct sld { long double ld; };
struct sq { _Float128 q; };

float test_sf(int c1, int c2, float a)
{
	struct sf s = { 0 };
	float r;

	if (c1) {
		if (c2)
			s.f = a;
		r = s.f;
	} else {
		r = s.f;
	}
	return r;
}

double test_sd(int c1, int c2, double a)
{
	struct sd s = { 0 };
	struct sd r;

	if (c1) {
		if (c2)
			s.d = a;
		r = s;
	} else {
		r = s;
	}
	return r.d;
}

long double test_sld(int c1, int c2, long double a)
{
	struct sld s = { 0 };
	long double r;

	if (c1) {
		if (c2)
			s.ld = a;
		r = s.ld;
	} else {
		r = s.ld;
	}
	return r;
}

_Float128 test_sq(int c1, int c2, _Float128 a)
{
	struct sq s = { 0 };
	_Float128 r;

	if (c1) {
		if (c2)
			s.q = a;
		r = s.q;
	} else {
		r = s.q;
	}
	return r;
}

float test_sf_fzero(int c1, int c2, float a)
{
	struct sf s = { 0.0f };
	float r;

	if (c1) {
		if (c2)
			s.f = a;
		r = s.f;
	} else {
		r = s.f;
	}
	return r;
}

float test_sf_fone(int c1, int c2, float a)
{
	struct sf s = { 1.0f };
	float r;

	if (c1) {
		if (c2)
			s.f = a;
		r = s.f;
	} else {
		r = s.f;
	}
	return r;
}

/*
 * check-name: llvm-ssa-float-struct-zero
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define float @test_sf
 * check-output-contains: store float %ARG3., ptr @s, align 4
 * check-output-contains: phi float
 * check-output-contains: define float @test_sf_fzero
 * check-output-contains: define float @test_sf_fone
 * check-output-contains: define double @test_sd
 * check-output-contains: define .* @test_sld
 * check-output-contains: define fp128 @test_sq
 */
