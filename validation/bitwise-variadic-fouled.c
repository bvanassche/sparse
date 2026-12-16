#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise be16;
typedef unsigned int __bitwise be32;

static void varfn(int n, ...) { (void)n; }

static void test(be16 a16, be32 a32)
{
	varfn(1, ~a16);
	varfn(1, a16);
	/* Same-width bitwise argument keeps its type intact */
	varfn(1, a32);
}

/*
 * check-name: bitwise-variadic-fouled
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-variadic-fouled.c:9:18: warning: restricted be16 degrades to integer
 * check-error-end
 */
