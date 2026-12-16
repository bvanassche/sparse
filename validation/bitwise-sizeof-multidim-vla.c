#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

unsigned long f_2d_cn(be32 n)
{
	return sizeof(int[2][n]);
}

unsigned long f_2d_mn(be32 m, be32 n)
{
	return sizeof(int[m][n]);
}

unsigned long f_3d(be32 k, be32 m, be32 n)
{
	return sizeof(int[k][m][n]);
}

/*
 * check-name: bitwise-sizeof-multidim-vla
 * check-command: sparse -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-sizeof-multidim-vla.c:6:16: warning: cast from restricted be32
bitwise-sizeof-multidim-vla.c:11:16: warning: cast from restricted be32
bitwise-sizeof-multidim-vla.c:11:16: warning: cast from restricted be32
bitwise-sizeof-multidim-vla.c:16:16: warning: cast from restricted be32
bitwise-sizeof-multidim-vla.c:16:16: warning: cast from restricted be32
bitwise-sizeof-multidim-vla.c:16:16: warning: cast from restricted be32
 * check-error-end
 */
