/*
 * A constant bitwise outer bound of a multi-dimensional VLA inside sizeof()
 * must emit only one -Wbitwise warning rather than both "degrades to integer"
 * and "cast from restricted".
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise bw_t;

void test_multidim_vla(int n)
{
	(void)sizeof(int [(__force bw_t)4][n]);
	enum { K = (__force bw_t)4 };
	(void)sizeof(int [K][n]);
	typedef int a_t[(__force bw_t)4][n];
	if (0)
		(void)sizeof(a_t);
	(void)sizeof(a_t);
}

/*
 * check-name: bitwise-sizeof-multidim-vla-once
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-sizeof-multidim-vla-once.c:12:15: warning: cast from restricted bw_t
bitwise-sizeof-multidim-vla-once.c:14:15: warning: cast from restricted bw_t
bitwise-sizeof-multidim-vla-once.c:18:15: warning: cast from restricted bw_t
 * check-error-end
 */
