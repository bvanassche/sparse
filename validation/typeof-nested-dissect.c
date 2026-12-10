int h(void) { return 0; }
static inline int h_inl(void) { return 0; }
int gx;

struct S_bf {
	typeof(typeof(h_inl())) bf : 3;
};
typedef typeof(typeof(h_inl())) __attribute__((mode(QI))) qi_t;

static void f(void)
{
	typeof(typeof(&h)) fp = &h;
	typeof(typeof(&h_inl)) fp2 = &h_inl;
	typeof(typeof(gx)) v = gx;
	typeof(struct { typeof(&h_inl) m; }) st = { &h_inl };
	struct S_bf sbf;
	qi_t qi;
	typeof(typeof(h_inl())) __attribute__((bitwise)) bw_local;
	(void)fp;
	(void)fp2;
	(void)v;
	(void)st;
	(void)sbf;
	(void)qi;
	(void)bw_local;
}

/*
 * check-name: typeof-nested-dissect
 * check-command: test-dissect -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: def \\. v fp                               int ( \\* )( \\.\\.\\. )
 * check-output-contains: def \\. v fp2                              int ( \\* )( \\.\\.\\. )
 * check-output-contains: def \\. v v                                int
 * check-output-contains: def \\. s :st
 * check-output-contains: def \\. m :st\\.m                            int ( \\* )( \\.\\.\\. )
 * check-output-contains: f[[:space:]]*-w- \\. m :st\\.m                            int ( \\* )( \\.\\.\\. )
 * check-output-contains: def   m S_bf\\.bf                          int :3
 * check-output-contains: def \\. v qi                               signed char
 * check-output-contains: def \\. v bw_local                         restricted int
 * check-output-excludes: unknown type 10
 * check-output-excludes: bad type
 */
