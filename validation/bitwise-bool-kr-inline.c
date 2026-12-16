#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef _Bool __bitwise bw_bool;
typedef unsigned short __bitwise be16;

static inline int kr_inl_bool(b)
	bw_bool b;
{
	return (__force int)b;
}
static inline int kr_inl_bool(int);

static inline int kr_inl_be16(x)
	be16 x;
{
	return (__force int)x;
}
static inline int kr_inl_be16(int);

int call_kr_inl(int v)
{
	return kr_inl_bool(v) + kr_inl_be16(v);
}

/*
 * check-name: bitwise-bool-kr-inline
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-bool-kr-inline.c:8:9: warning: non-ANSI definition of function 'kr_inl_bool'
bitwise-bool-kr-inline.c:15:9: warning: non-ANSI definition of function 'kr_inl_be16'
 * check-error-end
 */
