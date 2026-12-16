struct wide_box {
	__int128 a;
	unsigned _BitInt(70) b;
	_Float128 q;
	int c;
};

__int128 test_zero_i128_subload(int cond)
{
	struct wide_box box = {};

	if (cond)
		box.c = 42;
	return box.a;
}

unsigned _BitInt(70) test_zero_bi70_subload(int cond)
{
	struct wide_box box = {};

	if (cond)
		box.c = 7;
	return box.b;
}

_Float128 test_zero_f128_not_folded(int cond)
{
	struct wide_box box = {};

	if (cond)
		box.c = 9;
	return box.q;
}

__int128 test_deep_copy_chain_i128(__int128 v, int tail)
{
	struct wide_box s0 = {}, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;

	s0.a = v;
	s0.c = tail;
	s1 = s0;
	s2 = s1;
	s3 = s2;
	s4 = s3;
	s5 = s4;
	s6 = s5;
	s7 = s6;
	s8 = s7;
	s9 = s8;
	s10 = s9;
	s11 = s10;
	return s11.a;
}

/*
 * check-name: memops sub-load forwarding beyond 8 copies and 64 bits
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i128 @test_zero_i128_subload(
 * check-output-contains: define i128 @test_zero_bi70_subload(
 * check-output-pattern(2): ret i128 0$
 * check-output-contains: define fp128 @test_zero_f128_not_folded(
 * check-output-contains: load fp128,
 * check-output-excludes: load i128,
 * check-output-contains: define i128 @test_deep_copy_chain_i128(
 * check-output-contains: ret i128 %ARG1\\.$
 */
