struct S_sub {
	signed _BitInt(12) x;
};

struct S_short {
	signed short x;
};

struct S_f {
	float x;
};

struct S_p {
	void *p;
};

struct S_arr {
	int x[1];
};

struct S_nested {
	struct {
		short x;
	} s;
};

struct S_sub id(struct S_sub s)
{
	return s;
}

int f_use_arg(struct S_sub s)
{
	return s.x;
}

int f_cmp_sub(struct S_sub a, struct S_sub b)
{
	return a.x < b.x;
}

int f_cmp_short(struct S_short a)
{
	return a.x == 3;
}

int f_cmp_f(struct S_f a)
{
	return a.x > 1.0f;
}

double f_fpcast_f(struct S_f a)
{
	return (double)a.x;
}

int f_cmp_p(struct S_p a)
{
	return a.p == (void *)0;
}

int f_cmp_arr(struct S_arr a)
{
	return a.x[0] == 7;
}

int f_cmp_nested(struct S_nested a)
{
	return a.s.x == 5;
}

int f_cbr_sub(struct S_sub s)
{
	if (s.x)
		return 1;
	return 2;
}

/*
 * check-name: llvm-single-agg-extract
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define %struct\\.S_sub @id(%struct\\.S_sub %ARG1\\.)
 * check-output-contains: ret %struct\\.S_sub %ARG1\\.
 * check-output-contains: extractvalue %struct\\.S_sub %ARG1\\., 0
 * check-output-contains: extractvalue %struct\\.S_short %ARG1\\., 0
 * check-output-contains: extractvalue %struct\\.S_f %ARG1\\., 0
 * check-output-contains: extractvalue %struct\\.S_p %ARG1\\., 0
 * check-output-contains: extractvalue %struct\\.S_arr %ARG1\\., 0
 * check-output-contains: extractvalue \\[1 x i32\\] %0, 0
 * check-output-contains: extractvalue %struct\\.S_nested %ARG1\\., 0
 * check-output-contains: extractvalue %struct\\.anno %0, 0
 * check-output-pattern(4): trunc i16 .* to i12
 * check-output-pattern(4): sext i12 .* to i16
 * check-output-contains: fcmp ogt float %0, 1\\.000000e+00
 * check-output-contains: fpext float %0 to double
 * check-output-contains: icmp eq \\(i8\\*\\|ptr\\) %0, null
 */
