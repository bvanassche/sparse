#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

static void test_dup(int n)
{
	switch (0) {
	case 1: ;
		typedef int A[(int)(be32)1];
		break;
	case 0:
		(void)sizeof(int [sizeof(A) + n]);
		(void)sizeof(A);
	}
}

/*
 * check-name: bitwise-probe-clone-no-dup-warn
 * check-command: sparse -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-probe-clone-no-dup-warn.c:8:37: warning: cast to restricted be32
bitwise-probe-clone-no-dup-warn.c:8:32: warning: cast from restricted be32
 * check-error-end
 */
