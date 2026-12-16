#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;
typedef signed int __bitwise sbe32;
enum e_plain { EB_0 = 0, EB_1 = 1 };
enum e_bool : _Bool { EC_0 = 0, EC_1 = 1 };
enum r_bw { RBW_0 = (__force be32)0 };

static void test(be32 u32, sbe32 s32)
{
	/* Plain int 0, C int enumerator EB_0, forced casts, and bitwise enum 0 remain valid */
	be32 ok0 = 0;
	be32 ok1 = (be32)0;
	be32 ok2 = (__force be32)false;
	be32 ok3 = (__force be32)(enum e_plain)0;
	be32 ok4 = RBW_0;
	be32 ok5 = EB_0;

	/* Boolean (false, (bool)0, enum : _Bool zero) and non-bitwise enum casts must warn */
	be32 a1 = false;
	be32 a2 = (be32)false;
	be32 a3 = EC_0;
	be32 a4 = (be32)EC_0;
	be32 a5 = (enum e_plain)0;
	be32 a6 = (be32)(enum e_plain)0;
	be32 a7 = (_Bool)0;

	u32 |= false;
	u32 |= EC_0;
	u32 |= (enum e_plain)0;
	(void)(u32 < false);
	(void)(u32 & false);
	(void)(s32 == false);
	(void)(u32 < (enum e_plain)0);
	(void)(s32 == (enum e_plain)0);

	(void)ok0; (void)ok1; (void)ok2; (void)ok3; (void)ok4; (void)ok5;
	(void)a1; (void)a2; (void)a3; (void)a4; (void)a5; (void)a6; (void)a7;
}

/*
 * check-name: bitwise-typed-zero
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typed-zero.c:20:19: warning: incorrect type in initializer (different base types)
bitwise-typed-zero.c:20:19:    expected restricted be32 [usertype] a1
bitwise-typed-zero.c:20:19:    got bool
bitwise-typed-zero.c:21:20: warning: cast to restricted be32
bitwise-typed-zero.c:22:19: warning: incorrect type in initializer (different base types)
bitwise-typed-zero.c:22:19:    expected restricted be32 [usertype] a3
bitwise-typed-zero.c:22:19:    got bool
bitwise-typed-zero.c:23:20: warning: cast to restricted be32
bitwise-typed-zero.c:24:20: warning: incorrect type in initializer (different base types)
bitwise-typed-zero.c:24:20:    expected restricted be32 [usertype] a5
bitwise-typed-zero.c:24:20:    got unsigned int enum e_plain
bitwise-typed-zero.c:25:20: warning: cast to restricted be32
bitwise-typed-zero.c:26:20: warning: incorrect type in initializer (different base types)
bitwise-typed-zero.c:26:20:    expected restricted be32 [usertype] a7
bitwise-typed-zero.c:26:20:    got bool
bitwise-typed-zero.c:28:13: warning: invalid assignment: |=
bitwise-typed-zero.c:28:13:    left side has type restricted be32
bitwise-typed-zero.c:28:13:    right side has type bool
bitwise-typed-zero.c:29:13: warning: invalid assignment: |=
bitwise-typed-zero.c:29:13:    left side has type restricted be32
bitwise-typed-zero.c:29:13:    right side has type bool
bitwise-typed-zero.c:30:13: warning: invalid assignment: |=
bitwise-typed-zero.c:30:13:    left side has type restricted be32
bitwise-typed-zero.c:30:13:    right side has type unsigned int
bitwise-typed-zero.c:31:16: warning: restricted be32 degrades to integer
bitwise-typed-zero.c:32:16: warning: restricted be32 degrades to integer
bitwise-typed-zero.c:33:16: warning: restricted sbe32 degrades to integer
bitwise-typed-zero.c:34:16: warning: restricted be32 degrades to integer
bitwise-typed-zero.c:35:16: warning: restricted sbe32 degrades to integer
 * check-error-end
 */
