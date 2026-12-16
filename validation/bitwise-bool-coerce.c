#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef _Bool __bitwise bw_bool;
typedef unsigned int __bitwise be32;
enum e_b : _Bool { EB0 = 0, EB1 = 1 };
typedef enum e_b __bitwise bw_eb;

static bw_bool g1 = (__force bw_bool)2;
static bw_eb g2 = (__force bw_eb)3;
static _Bool c_b = (__force bw_bool)2;
static bw_bool c_eb = (__force bw_eb)2;

void test(be32 be, bw_bool b, bw_eb eb, _Bool plain)
{
	bw_bool x = b;
	bw_bool bad1 = be;
	bw_eb bad2 = be;
	bw_bool bad3 = eb;
	_Bool ok1 = b;
	_Bool ok2 = eb;

	x = plain;
	eb = plain;
	(void)x;
	(void)bad1;
	(void)bad2;
	(void)bad3;
	(void)ok1;
	(void)ok2;
}

/*
 * check-name: bitwise-bool-coerce
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-bool-coerce.c:11:24: warning: incorrect type in initializer (different base types)
bitwise-bool-coerce.c:11:24:    expected restricted bw_bool static [toplevel] [usertype] c_eb
bitwise-bool-coerce.c:11:24:    got restricted e_b [usertype]
bitwise-bool-coerce.c:16:24: warning: incorrect type in initializer (different base types)
bitwise-bool-coerce.c:16:24:    expected restricted bw_bool [usertype] bad1
bitwise-bool-coerce.c:16:24:    got restricted be32 [usertype] be
bitwise-bool-coerce.c:17:22: warning: incorrect type in initializer (different base types)
bitwise-bool-coerce.c:17:22:    expected restricted e_b [usertype] bad2
bitwise-bool-coerce.c:17:22:    got restricted be32 [usertype] be
bitwise-bool-coerce.c:18:24: warning: incorrect type in initializer (different base types)
bitwise-bool-coerce.c:18:24:    expected restricted bw_bool [usertype] bad3
bitwise-bool-coerce.c:18:24:    got restricted e_b [usertype] eb
bitwise-bool-coerce.c:22:11: warning: incorrect type in assignment (different base types)
bitwise-bool-coerce.c:22:11:    expected restricted bw_bool [usertype] x
bitwise-bool-coerce.c:22:11:    got bool plain
bitwise-bool-coerce.c:23:12: warning: incorrect type in assignment (different base types)
bitwise-bool-coerce.c:23:12:    expected restricted e_b [usertype] eb
bitwise-bool-coerce.c:23:12:    got bool plain
bitwise-bool-coerce.c:8:38: warning: odd constant _Bool cast (2 becomes 1)
bitwise-bool-coerce.c:9:34: warning: odd constant _Bool cast (3 becomes 1)
bitwise-bool-coerce.c:10:37: warning: odd constant _Bool cast (2 becomes 1)
bitwise-bool-coerce.c:11:38: warning: odd constant _Bool cast (2 becomes 1)
 * check-error-end
 */
