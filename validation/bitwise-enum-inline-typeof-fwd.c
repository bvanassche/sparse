#define __bitwise __attribute__((bitwise))

enum __bitwise E1 { A1 = 1 };
enum __bitwise E3 : int { A3 = 1 };

static inline void inl(void)
{
	_Static_assert(__builtin_types_compatible_p(typeof((enum E1)1), typeof(A1)), "inline E1");
	_Static_assert(__builtin_types_compatible_p(typeof((enum E3)1), typeof(A3)), "inline E3");
}

typedef typeof((enum E1)0) t_e1;

void test_typeof_bitwise_enum(void)
{
	t_e1 __bitwise x;

	x = A1;
	x = 1;
	(void)x;
}

enum e_fwd;
enum e_fwd __attribute__((bitwise));
enum e_fwd { B = 1 };

void test_fwd_bitwise_enum(void)
{
	enum e_fwd y = B;

	y = 1;
	(void)y;
}

/*
 * check-name: bitwise-enum-inline-typeof-fwd
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-enum-inline-typeof-fwd.c:8:61: warning: cast to restricted E1
bitwise-enum-inline-typeof-fwd.c:9:61: warning: cast to restricted E3
bitwise-enum-inline-typeof-fwd.c:19:11: warning: incorrect type in assignment (different base types)
bitwise-enum-inline-typeof-fwd.c:19:11:    expected restricted E1 enum E1 [assigned] [usertype] x
bitwise-enum-inline-typeof-fwd.c:19:11:    got int
bitwise-enum-inline-typeof-fwd.c:31:11: warning: incorrect type in assignment (different base types)
bitwise-enum-inline-typeof-fwd.c:31:11:    expected restricted e_fwd enum e_fwd y
bitwise-enum-inline-typeof-fwd.c:31:11:    got int
 * check-error-end
 */
