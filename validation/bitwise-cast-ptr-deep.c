#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;
typedef unsigned int u32;

extern be32 fn_ret(void);
extern void fn_arg(be32);
extern void fn_p(be32 *);
extern void fn_pp(be32 **);
extern be32 *fn_rp(void);

static void test(be32 **bpp, be32 ***bppp, void **vpp,
		 be32 (*bap)[4], u32 (*uap)[4])
{
	be32 arr[4] = { 0 };
	u32 (*fp)(void) = (u32 (*)(void))fn_ret;
	void (*fp2)(u32) = (void (*)(u32))fn_arg;
	void (*f_ok)(void *) = (void (*)(void *))fn_p;
	void (*f_bad)(void **) = (void (*)(void **))fn_pp;
	void *(*f_rok)(void) = (void *(*)(void))fn_rp;
	u32 *pa0 = (u32 *)arr;
	u32 *pa1 = (u32 *)&arr;
	u32 (*pa3)[4] = (u32 (*)[4])bap;
	be32 (*pa4)[4] = (be32 (*)[4])uap;
	void **pp1 = (void **)bpp;
	be32 **pp2 = (be32 **)vpp;
	void **pp3 = (void **)bppp;
	void *vp_ok1 = (void *)bpp;
	void *vp_ok2 = (void *)&arr;
	void *vp_ok3 = (void *)fn_ret;
	be32 **pp_ok = (be32 **)(void *)bpp;

	(void)fp; (void)fp2; (void)f_ok; (void)f_bad; (void)f_rok;
	(void)pa0; (void)pa1; (void)pa3; (void)pa4;
	(void)pp1; (void)pp2; (void)pp3;
	(void)vp_ok1; (void)vp_ok2; (void)vp_ok3; (void)pp_ok;
}

/*
 * check-name: bitwise-cast-ptr-deep
 * check-command: sparse -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
bitwise-cast-ptr-deep.c:15:28: warning: cast from restricted be32 ( * )( ... )
bitwise-cast-ptr-deep.c:16:29: warning: cast from void ( * )( ... )
bitwise-cast-ptr-deep.c:18:35: warning: cast from void ( * )( ... )
bitwise-cast-ptr-deep.c:20:21: warning: cast from restricted be32 *
bitwise-cast-ptr-deep.c:21:21: warning: cast from restricted be32 [usertype] ( * )[4]
bitwise-cast-ptr-deep.c:22:26: warning: cast from restricted be32 [usertype] ( *bap )[4]
bitwise-cast-ptr-deep.c:23:27: warning: cast to restricted be32 [usertype] ( * )[4]
bitwise-cast-ptr-deep.c:24:23: warning: cast from restricted be32 [usertype] **bpp
bitwise-cast-ptr-deep.c:25:23: warning: cast to restricted be32 [usertype] **
bitwise-cast-ptr-deep.c:26:23: warning: cast from restricted be32 [usertype] ***bppp
 * check-error-end
 */
