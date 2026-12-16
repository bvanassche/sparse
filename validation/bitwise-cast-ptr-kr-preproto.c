#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned short __bitwise be16;
typedef unsigned int __bitwise be32;

int f_narrow(x)
	be16 x;
{
	return (__force int)x;
}

void f_narrow_p(int);
void f_narrow_p(x)
	be16 x;
{
	(void)x;
}

void f_w32(be32 x);
void f_w32(x)
	be32 x;
{
	(void)x;
}

void f_ptr(be32 *p);
void f_ptr(p)
	be32 *p;
{
	(void)p;
}

void test(void)
{
	void **p1 = (void **)&f_narrow;
	void **p2 = (void **)&f_narrow_p;
	void **p3 = (void **)&f_w32;
	void **p4 = (void **)&f_ptr;
	int (*q)(be16) = (int (*)(be16))&f_narrow;

	(void)p1;
	(void)p2;
	(void)p3;
	(void)p4;
	(void)q;
}

/*
 * check-name: bitwise-cast-ptr-kr-preproto
 * check-command: sparse -std=gnu17 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
bitwise-cast-ptr-kr-preproto.c:7:9: warning: non-ANSI definition of function 'f_narrow'
bitwise-cast-ptr-kr-preproto.c:14:9: warning: non-ANSI definition of function 'f_narrow_p'
bitwise-cast-ptr-kr-preproto.c:21:9: warning: non-ANSI definition of function 'f_w32'
bitwise-cast-ptr-kr-preproto.c:28:9: warning: non-ANSI definition of function 'f_ptr'
bitwise-cast-ptr-kr-preproto.c:37:22: warning: cast from void ( * )( ... )
bitwise-cast-ptr-kr-preproto.c:38:22: warning: cast from void ( * )( ... )
bitwise-cast-ptr-kr-preproto.c:39:27: warning: cast to int ( * )( ... )
 * check-error-end
 */
