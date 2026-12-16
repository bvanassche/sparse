typedef unsigned short __attribute__((bitwise)) be16;
typedef unsigned short __attribute__((bitwise)) le16;
typedef unsigned int __attribute__((bitwise)) be32;
typedef typeof(~(be16)0) f_be16;
typedef typeof(~(le16)0) f_le16;

extern int (*g)(f_be16);
extern int (*g)(f_le16);

static void test(f_be16 *p, f_le16 *q, be32 b)
{
	_Static_assert(__builtin_types_compatible_p(f_be16, f_le16) == 0, "ok");
	p = q;
	int bad = b;
	(void)p;
	(void)bad;
}

/*
 * check-name: bitwise-fouled-type-difference
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-type-difference.c:13:11: warning: incorrect type in assignment (different base types)
bitwise-fouled-type-difference.c:13:11:    expected fouled restricted be16 [usertype] *p
bitwise-fouled-type-difference.c:13:11:    got fouled restricted le16 [usertype] *q
bitwise-fouled-type-difference.c:14:19: warning: incorrect type in initializer (different base types)
bitwise-fouled-type-difference.c:14:19:    expected int bad
bitwise-fouled-type-difference.c:14:19:    got restricted be32 [usertype] b
bitwise-fouled-type-difference.c:8:12: error: symbol 'g' redeclared with different type (incompatible argument 1 (different base types)):
bitwise-fouled-type-difference.c:8:12:    int ( *extern [addressable] [toplevel] g )( ... )
bitwise-fouled-type-difference.c:7:12: note: previously declared as:
bitwise-fouled-type-difference.c:7:12:    int ( *extern [addressable] [toplevel] g )( ... )
 * check-error-end
 */
