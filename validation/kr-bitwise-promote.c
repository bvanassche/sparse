#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned short __bitwise __be16;

void kr_mismatch(__be16);
void kr_mismatch(x) __be16 x; { (void)x; }

static void kr_ok(int);
static void kr_ok(x) __be16 x; { (void)x; }

static void kr_def(x) __be16 x; { (void)x; }

static void test(void)
{
	void (*fp_bad)(__be16) = kr_def;
	void (*fp_ok)(int) = kr_def;

	kr_def(42);
	kr_def((__force __be16)42);
	(void)fp_bad;
	(void)fp_ok;
}

/*
 * check-name: kr-bitwise-promote
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-bitwise-promote.c:6:6: error: symbol 'kr_mismatch' redeclared with different type (incompatible argument 1 (different base types)):
kr-bitwise-promote.c:6:6:    void extern [addressable] [toplevel] kr_mismatch( ... )
kr-bitwise-promote.c:5:6: note: previously declared as:
kr-bitwise-promote.c:5:6:    void extern [addressable] [toplevel] kr_mismatch( ... )
kr-bitwise-promote.c:15:34: warning: incorrect type in initializer (incompatible argument 1 (different base types))
kr-bitwise-promote.c:15:34:    expected void ( *fp_bad )( ... )
kr-bitwise-promote.c:15:34:    got void ( * )( ... )
kr-bitwise-promote.c:18:16: warning: incorrect type in argument 1 (different base types)
kr-bitwise-promote.c:18:16:    expected restricted __be16 [usertype] x
kr-bitwise-promote.c:18:16:    got int
 * check-error-end
 */
