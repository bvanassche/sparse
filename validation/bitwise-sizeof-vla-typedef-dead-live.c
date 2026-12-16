typedef unsigned int __attribute__((bitwise)) be32;

void dead_then_live(be32 n)
{
	typedef int vla[n];

	if (0)
		(void)sizeof(vla);
	(void)sizeof(vla);
}

void dead_then_live_2d(be32 n)
{
	typedef int mat[2][n];

	if (0)
		(void)sizeof(mat);
	(void)sizeof(mat);
}

/*
 * check-name: bitwise-sizeof-vla-typedef-dead-live
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-sizeof-vla-typedef-dead-live.c:9:15: warning: cast from restricted be32
bitwise-sizeof-vla-typedef-dead-live.c:18:15: warning: cast from restricted be32
 * check-error-end
 */
