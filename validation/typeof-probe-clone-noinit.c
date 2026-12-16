#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct s_flex_e {
	int n;
	long d[];
};

struct s_noinit_typeof {
	struct s_flex_e a[1];
};

static int test_typeof_type_probe(void)
{
	int ok = __builtin_constant_p(((typeof(struct { be32 a; })){ .a = 1 }).a);
	int bad = __builtin_constant_p((typeof(be32))0);

	if (0)
		(void)sizeof(typeof(struct s_noinit_typeof));
	{
		struct s_noinit_typeof s;

		(void)s;
	}
	return ok + bad;
}

/*
 * check-name: typeof-probe-clone-noinit
 * check-command: sparse -std=gnu23 -Wbitwise -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
typeof-probe-clone-noinit.c:15:75: warning: incorrect type in initializer (different base types)
typeof-probe-clone-noinit.c:15:75:    expected restricted be32 [usertype] a
typeof-probe-clone-noinit.c:15:75:    got int
typeof-probe-clone-noinit.c:10:26: warning: array of flexible structures
 * check-error-end
 */
