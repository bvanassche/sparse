int f_lbl_init(int i)
{
	static void *p = &&l1;
	static void *jt[] = { &&l0, &&l1 };
	static struct {
		void *p;
	} s = { &&l1 };

	if (i < 0)
		goto *p;
	if (i == 9)
		goto *s.p;
	goto *jt[i & 1];
l0:
	return 10;
l1:
	return 20;
}

int f_diff(void)
{
	static long d = &&l1 - &&l0;
l0:
	return 1;
l1:
	return (int)d;
}

/*
 * check-name: compile-i386-static-label-init
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(4): ^[[:space:]]*\\.long[[:space:]]*\\.LS0x
 *
 * check-error-start
backend/compile-i386-static-label-init.c:22:30: warning: label address initializer not implemented
 * check-error-end
 */
