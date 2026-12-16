#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;
typedef unsigned short __bitwise be16;

void kr_fn(x, y)
	be32 x;
	be16 y;
{
	(void)x;
	(void)y;
}

static void caller(void)
{
	void (*p1)(int, int) = &kr_fn;
	void (*p2)(be32, be16) = &kr_fn;
	void (*p_ok)(be32, int) = &kr_fn;

	(void)p1;
	(void)p2;
	(void)p_ok;
}

/*
 * check-name: bitwise-cast-ptr-kr
 * check-command: sparse -std=gnu17 -Wbitwise -Wbitwise-pointer -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
bitwise-cast-ptr-kr.c:15:33: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-cast-ptr-kr.c:15:33:    expected void ( *p1 )( ... )
bitwise-cast-ptr-kr.c:15:33:    got void ( * )( ... )
bitwise-cast-ptr-kr.c:16:35: warning: incorrect type in initializer (incompatible argument 2 (different base types))
bitwise-cast-ptr-kr.c:16:35:    expected void ( *p2 )( ... )
bitwise-cast-ptr-kr.c:16:35:    got void ( * )( ... )
 * check-error-end
 */
