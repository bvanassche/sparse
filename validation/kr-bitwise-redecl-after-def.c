#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise __be16;
typedef unsigned int __bitwise __be32;
typedef unsigned int u32;

void f_after(x) __be32 x; { (void)x; }
void f_after();

void f_narrow(x) __be16 x; { (void)x; }
void f_narrow();

void k4(p) int (*p)(__be32); { (void)p; }
void k4();

void f_kr_unproto(x) __be32 x; { (void)x; }
void f_unproto();

static int takes_u32(u32 x) { return (int)x; }
static int takes_be32(__be32 x) { (void)x; return 0; }

static void test(int c)
{
	void (*fp_ok)(__be32) = f_after;
	void (*fp_bad)(int) = f_after;
	void (*fp_n_ok)(int) = f_narrow;
	void (*fp_n_bad)(__be16) = f_narrow;

	f_after(42);
	k4(takes_u32);
	k4(takes_be32);
	(c ? f_unproto : f_kr_unproto)(42);

	(void)fp_ok; (void)fp_bad; (void)fp_n_ok; (void)fp_n_bad;
}

/*
 * check-name: kr-bitwise-redecl-after-def
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-bitwise-redecl-after-def.c:24:31: warning: incorrect type in initializer (incompatible argument 1 (different base types))
kr-bitwise-redecl-after-def.c:24:31:    expected void ( *fp_bad )( ... )
kr-bitwise-redecl-after-def.c:24:31:    got void ( * )( ... )
kr-bitwise-redecl-after-def.c:26:36: warning: incorrect type in initializer (incompatible argument 1 (different base types))
kr-bitwise-redecl-after-def.c:26:36:    expected void ( *fp_n_bad )( ... )
kr-bitwise-redecl-after-def.c:26:36:    got void ( * )( ... )
kr-bitwise-redecl-after-def.c:28:17: warning: incorrect type in argument 1 (different base types)
kr-bitwise-redecl-after-def.c:28:17:    expected restricted __be32 [usertype] x
kr-bitwise-redecl-after-def.c:28:17:    got int
kr-bitwise-redecl-after-def.c:29:12: warning: incorrect type in argument 1 (incompatible argument 1 (different base types))
kr-bitwise-redecl-after-def.c:29:12:    expected int ( *p )( ... )
kr-bitwise-redecl-after-def.c:29:12:    got int ( * )( ... )
kr-bitwise-redecl-after-def.c:31:40: warning: incorrect type in argument 1 (different base types)
kr-bitwise-redecl-after-def.c:31:40:    expected restricted __be32 [usertype] x
kr-bitwise-redecl-after-def.c:31:40:    got int
 * check-error-end
 */
