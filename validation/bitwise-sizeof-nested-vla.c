#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;
typedef unsigned short __bitwise be16;

static void test_nested_vla(be32 n, be32 m, be16 n16)
{
	struct s_dead_vla {
		int a[n];
	};

	(void)sizeof(struct { int a[n]; });
	(void)sizeof(struct { int a[1 + (m & (__force be32)0)]; });
	(void)sizeof(int[~n16]);

	if (0)
		(void)sizeof(struct s_dead_vla);
	{
		struct s_dead_vla s;
		(void)s;
	}
}

/*
 * check-name: bitwise-sizeof-nested-vla
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-sizeof-nested-vla.c:12:37: warning: restricted be32 degrades to integer
bitwise-sizeof-nested-vla.c:13:44: warning: restricted be32 degrades to integer
bitwise-sizeof-nested-vla.c:14:15: warning: cast from restricted be16
bitwise-sizeof-nested-vla.c:9:23: warning: restricted be32 degrades to integer
 * check-error-end
 */
