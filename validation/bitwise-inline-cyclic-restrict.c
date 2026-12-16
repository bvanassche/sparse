#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

static inline int foo(int p)
{
	struct S;
	typedef __typeof__(p + (long)(struct S *)0) __bitwise bw_t;
	struct S {
		bw_t bval;
	};
	bw_t x = (__force bw_t)0;
	struct S s = { x };

	return s.bval == x;
}

int bar(int p)
{
	return foo(p);
}

/*
 * check-name: bitwise-inline-cyclic-restrict
 * check-command: sparse -Wbitwise -Wno-decl $file
 */
