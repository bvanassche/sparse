enum ef : unsigned char;

void use_cl_box(const void *p);

static inline int f_cl_reexam(int a)
{
	struct local_box {
		char c;
		enum ef e;
	};
	auto r = (struct local_box){ .c = a, .e = (enum ef)2 };
	_Static_assert(sizeof(r) > 0, "cl_reexam");
	int v = r.e;
	use_cl_box(&r);
	return v;
}

static inline int f_cl_uninline(int a)
{
	struct local_box2 {
		char c;
		enum ef e;
	};
	auto r = (struct local_box2){ .c = a, .e = (enum ef)3 };
	_Static_assert(sizeof(r) > 0, "cl_uninline");
	int v = r.e;
	use_cl_box(&r);
	return v;
}

static inline int f_union_cast(int a)
{
	struct local_s {
		char c;
		enum ef e;
	} s = { .c = 1, .e = (enum ef)a };
	union local_u {
		struct local_s st;
		unsigned long long w;
	};
	auto r = (union local_u)s;
	_Static_assert(sizeof(r) > 0, "union_reexam");
	return r.st.e;
}

enum ef : unsigned char {
	EF_2 = 2,
	EF_3 = 3,
} __attribute__((aligned(16)));

int (*fp_cl_uninline)(int) = f_cl_uninline;

int call_reexam(int a)
{
	return f_cl_reexam(a) + f_union_cast(a);
}

/*
 * check-name: reexam-inline-cl-enum-align
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: store\.8.*\$2.*16\\[
 * check-output-contains: store\.8.*\$3.*16\\[
 * check-output-contains: add\.32.*\$2$
 * check-output-contains: ret\.32.*\$3$
 * check-output-excludes: store\.16.*\$0.*0\\[<anon
 * check-output-excludes: [[:space:]]1\\[<anon
 */
