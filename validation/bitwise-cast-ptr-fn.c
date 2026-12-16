#define __bitwise __attribute__((bitwise))
typedef unsigned int u32;
typedef unsigned int __bitwise be32;

extern be32 fn_ret(void);
extern void fn_arg(be32);
extern void fn_2a(int, be32);
extern void fn_va(int, ...);
extern void fn_plain(int);

static void test(void *vp, void **vpp, u32 *up, be32 **bpp, void (**fpp)(be32))
{
	/* Intentional ptr_depth == 1 void * exemptions remain clean */
	(void)(be32 **)vp;
	(void)(void *)fn_ret;
	(void)(void (*)(int, be32))fn_2a;
	(void)(void (*)(void))fn_plain;

	/* Mismatched pointer depth and function-to-object casts */
	(void)(u32 *)bpp;
	(void)(be32 **)up;
	(void)(u32 *)fn_ret;
	(void)(be32 (*)(void))up;

	/* Deep void ** <-> function pointer casts */
	(void)(void **)fn_ret;
	(void)(void **)fn_arg;
	(void)(void **)fpp;
	(void)(be32 (**)(void))vpp;

	/* Function pointer casts with trailing or variadic bitwise parameters */
	(void)(void (*)(void))fn_arg;
	(void)(void (*)(int))fn_2a;
	(void)(void (*)(int, ...))fn_2a;
	(void)(void (*)(int, be32))fn_va;
}

/*
 * check-name: bitwise-cast-ptr-fn
 * check-command: sparse -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
bitwise-cast-ptr-fn.c:20:16: warning: cast from restricted be32 [usertype] **bpp
bitwise-cast-ptr-fn.c:21:16: warning: cast to restricted be32 [usertype] **
bitwise-cast-ptr-fn.c:22:16: warning: cast from restricted be32 ( * )( ... )
bitwise-cast-ptr-fn.c:23:16: warning: cast to restricted be32 ( * )( ... )
bitwise-cast-ptr-fn.c:26:16: warning: cast from restricted be32 ( * )( ... )
bitwise-cast-ptr-fn.c:27:16: warning: cast from void ( * )( ... )
bitwise-cast-ptr-fn.c:28:16: warning: cast from void ( **fpp )( ... )
bitwise-cast-ptr-fn.c:29:16: warning: cast to restricted be32 ( ** )( ... )
bitwise-cast-ptr-fn.c:32:16: warning: cast from void ( * )( ... )
bitwise-cast-ptr-fn.c:33:16: warning: cast from void ( * )( ... )
bitwise-cast-ptr-fn.c:34:16: warning: cast from void ( * )( ... )
bitwise-cast-ptr-fn.c:35:16: warning: cast to void ( * )( ... )
 * check-error-end
 */
