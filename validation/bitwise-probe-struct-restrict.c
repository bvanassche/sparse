#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;
typedef unsigned int __bitwise le32;

struct s_restrict_probe {
	be32 a;
	le32 b;
};

static int test_struct_restrict_probe(void)
{
	struct s_restrict_probe live = { 0 };
	int k = __builtin_constant_p(((struct s_restrict_probe){ .a = 1 }).a);
	struct s_restrict_probe bad = { .a = 0, .b = live.a };

	(void)live;
	(void)bad;
	return k;
}

/*
 * check-name: bitwise-probe-struct-restrict
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-probe-struct-restrict.c:13:71: warning: incorrect type in initializer (different base types)
bitwise-probe-struct-restrict.c:13:71:    expected restricted be32 [usertype] a
bitwise-probe-struct-restrict.c:13:71:    got int
bitwise-probe-struct-restrict.c:14:58: warning: incorrect type in initializer (different base types)
bitwise-probe-struct-restrict.c:14:58:    expected restricted le32 [usertype] b
bitwise-probe-struct-restrict.c:14:58:    got restricted be32 [usertype] a
 * check-error-end
 */
