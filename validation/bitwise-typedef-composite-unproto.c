#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

typedef void (*fn_unproto_t)();
typedef fn_unproto_t fn_u2_t;
typedef typeof(fn_u2_t) fn_u3_t;
typedef void (*fn_unproto_t)(be32);

static void takes_int(int x) { (void)x; }
static void takes_be32(be32 x) { (void)x; }

static void test(void)
{
	fn_u2_t ok2 = takes_be32;
	fn_u2_t bad2 = takes_int;
	fn_u3_t ok3 = takes_be32;
	fn_u3_t bad3 = takes_int;

	(void)ok2; (void)bad2; (void)ok3; (void)bad3;
}

/*
 * check-name: bitwise-typedef-composite-unproto
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typedef-composite-unproto.c:15:24: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-composite-unproto.c:15:24:    expected void ( *[usertype] bad2 )( ... )
bitwise-typedef-composite-unproto.c:15:24:    got void ( * )( ... )
bitwise-typedef-composite-unproto.c:17:24: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-composite-unproto.c:17:24:    expected void ( *[usertype] bad3 )( ... )
bitwise-typedef-composite-unproto.c:17:24:    got void ( * )( ... )
 * check-error-end
 */
