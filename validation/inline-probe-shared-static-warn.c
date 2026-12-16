typedef int __attribute__((bitwise)) bw_t;

struct S {
	bw_t a;
	int b;
};

static inline int f1(void)
{
	static bw_t x = 1;

	return (int)x;
}

static inline int f2(void)
{
	static bw_t x = 1;

	return (int)x;
}

static inline int f3(void)
{
	static struct S x = { .a = 1, .b = 2, .b = 3 };

	return x.b;
}

static inline int f4(void)
{
	static bw_t x = 1;

	return (int)x;
}

int test_if_probe(void)
{
	if (f1())
		return 1;
	return 0;
}

int test_if_followup(void)
{
	return f1();
}

int test_dead_bcp_vla_and_live(void)
{
	if (0) {
		int a[__builtin_constant_p(f2()) + 1];

		(void)a;
	}
	return f2();
}

int test_dead_bcp_compound_and_live(void)
{
	if (0) {
		int a[__builtin_constant_p(f3()) + 1];

		(void)a;
	}
	return f3();
}

int test_direct_dead_still_suppressed(void)
{
	if (0) {
		static bw_t dead = 1;

		(void)dead;
	}
	return 0;
}

unsigned long test_bos_arg1_probe(void)
{
	char buf[8];

	return __builtin_object_size(buf, f4());
}

/*
 * check-name: inline-probe-shared-static-warn
 * check-command: sparse -Wbitwise -Woverride-init -Wno-decl $file
 *
 * check-error-start
inline-probe-shared-static-warn.c:10:25: warning: incorrect type in initializer (different base types)
inline-probe-shared-static-warn.c:10:25:    expected restricted bw_t static [usertype] x
inline-probe-shared-static-warn.c:10:25:    got int
inline-probe-shared-static-warn.c:12:17: warning: cast from restricted bw_t
inline-probe-shared-static-warn.c:12:17: warning: cast from restricted bw_t
inline-probe-shared-static-warn.c:17:25: warning: incorrect type in initializer (different base types)
inline-probe-shared-static-warn.c:17:25:    expected restricted bw_t static [usertype] x
inline-probe-shared-static-warn.c:17:25:    got int
inline-probe-shared-static-warn.c:19:17: warning: cast from restricted bw_t
inline-probe-shared-static-warn.c:24:36: warning: incorrect type in initializer (different base types)
inline-probe-shared-static-warn.c:24:36:    expected restricted bw_t [usertype] a
inline-probe-shared-static-warn.c:24:36:    got int
inline-probe-shared-static-warn.c:24:40: warning: Initializer entry defined twice
inline-probe-shared-static-warn.c:24:48:   also defined here
inline-probe-shared-static-warn.c:31:25: warning: incorrect type in initializer (different base types)
inline-probe-shared-static-warn.c:31:25:    expected restricted bw_t static [usertype] x
inline-probe-shared-static-warn.c:31:25:    got int
inline-probe-shared-static-warn.c:33:17: warning: cast from restricted bw_t
 * check-error-end
 */
