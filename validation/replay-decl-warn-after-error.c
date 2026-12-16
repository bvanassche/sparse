#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32_t;

static inline int helper_local(void)
{
	static const int x = (be32_t)0;
	return x;
}

void bad_fn(int n)
{
	switch (0) {
	case n:
	case helper_local():
		break;
	}
}

int good_fn(void)
{
	return helper_local();
}

/*
 * check-name: replay-decl-warn-after-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
replay-decl-warn-after-error.c:13:14: error: Expected constant expression in case statement
replay-decl-warn-after-error.c:14:26: error: Expected constant expression in case statement
replay-decl-warn-after-error.c:6:31: warning: incorrect type in initializer (different base types)
replay-decl-warn-after-error.c:6:31:    expected int static const x
replay-decl-warn-after-error.c:6:31:    got restricted be32_t [usertype]
 * check-error-end
 */
