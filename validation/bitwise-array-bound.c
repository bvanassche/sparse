#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise __be32;
typedef unsigned short __bitwise __be16;

static const __be32 N32 = (__force __be32)4;
static constexpr __be32 CE32 = (__force __be32)4;
static int arr_const[N32];
static int arr_ce[CE32];
static int arr_cast[(__force __be32)4];

static void test_vla(__be32 n, __be16 n16)
{
	int vla[n];
	int vla_f[~n16];
	int sz = (int)sizeof(int[n]);

	if (0) {
		int dead_vla[n];
		(void)dead_vla;
	}
	(void)vla;
	(void)vla_f;
	(void)sz;
	(void)arr_const;
	(void)arr_ce;
	(void)arr_cast;
}

/*
 * check-name: bitwise-array-bound
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-array-bound.c:8:22: warning: restricted __be32 degrades to integer
bitwise-array-bound.c:9:19: warning: restricted __be32 degrades to integer
bitwise-array-bound.c:10:22: warning: restricted __be32 degrades to integer
bitwise-array-bound.c:14:17: warning: restricted __be32 degrades to integer
bitwise-array-bound.c:15:19: warning: restricted __be16 degrades to integer
bitwise-array-bound.c:16:23: warning: cast from restricted __be32
 * check-error-end
 */
