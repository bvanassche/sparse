/*
 * memops.c must place OP_PHISOURCE instructions in immediate predecessor
 * blocks of the OP_PHI block rather than in dominating ancestor blocks.
 */
struct sf {
	float f;
};

float test_sf_nested(int c1, int c2, float a)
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

float test_ptr_nested(float *p, int c1, int c2, float a)
{
	*p = 1.0f;
	if (c1) {
		if (c2)
			*p = a;
		return *p;
	}
	return *p;
}

/*
 * check-name: llvm-memops-phi-pred
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define float @test_sf_nested
 * check-output-contains: define float @test_ptr_nested
 */
