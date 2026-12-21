/*
 * Uninitialized local float aggregate members must not be folded to integer
 * value_pseudo(0), which causes sparse-llvm to fail with
 * "no value possible for float".
 */
struct SF {
	float f;
	int y;
};

float f_uninit_float(int c)
{
	struct SF s;

	if (c)
		s.y = 1;
	return s.f;
}

float f_guarded_float(int c)
{
	struct SF s;

	if (c == 99)
		return s.f;
	return 0.0f;
}

float f_entry_float(void)
{
	struct SF s;

	return s.f;
}

/*
 * check-name: llvm-memops-uninit-float
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define float @f_uninit_float
 * check-output-contains: define float @f_guarded_float
 * check-output-contains: define float @f_entry_float
 */
