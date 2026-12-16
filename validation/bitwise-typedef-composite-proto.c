#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

typedef void (*cb_p)(be32);
typedef void (*cb_p)();

typedef void (*(*nested_cb_p)(int))();
typedef void (*(*nested_cb_p)(int))(be32);
typedef void (*(*nested_cb_p)(int))();

static void takes_int(int x) { (void)x; }
static void takes_be32(be32 x) { (void)x; }
static void (*takes_i_ret_be32(int x))(be32) { (void)x; return takes_be32; }
static void (*takes_i_ret_int(int x))(int) { (void)x; return takes_int; }

static void test(void)
{
	cb_p ok = takes_be32;
	cb_p bad = takes_int;
	void (*bad_cast)(int) = (cb_p)0;
	nested_cb_p nok = takes_i_ret_be32;
	nested_cb_p nbad = takes_i_ret_int;

	(void)ok; (void)bad; (void)bad_cast; (void)nok; (void)nbad;
}

/*
 * check-name: bitwise-typedef-composite-proto
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typedef-composite-proto.c:19:20: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-composite-proto.c:19:20:    expected void ( *[usertype] bad )( ... )
bitwise-typedef-composite-proto.c:19:20:    got void ( * )( ... )
bitwise-typedef-composite-proto.c:20:34: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-composite-proto.c:20:34:    expected void ( *bad_cast )( ... )
bitwise-typedef-composite-proto.c:20:34:    got void ( *[usertype]  )( ... )
bitwise-typedef-composite-proto.c:22:28: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-composite-proto.c:22:28:    expected void ( *( *[usertype] nbad )( ... ) )( ... )
bitwise-typedef-composite-proto.c:22:28:    got void ( *( * )( ... ) )( ... )
 * check-error-end
 */
