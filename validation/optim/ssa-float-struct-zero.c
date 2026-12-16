/*
 * SSA conversion must not promote zero-initialized single-float-field structs
 * across multiple blocks, preserving conditional stores and valid PHI uses.
 */
struct sf { float f; };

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

/*
 * check-name: ssa-float-struct-zero
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: store\\.32 *\\$0 -> 0\\[s\\]
 * check-output-contains: store\\.32 *%arg3 -> 0\\[s\\]
 * check-output-contains: phi\\.32
 */
