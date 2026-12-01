/* C11 unprototyped function-pointer compatibility and u8"" string literal ranking */
#define OV __attribute__((overloadable))
#define IS(e, T) _Static_assert(_Generic((e), T: 1, default: 0), #e)

extern int f_noproto(int (*fp)()) OV;
extern double f_noproto(_Bool b) OV;

extern int f_short(int (*fp)()) OV;
extern double f_short(_Bool b) OV;

extern int f_var(int (*fp)()) OV;
extern double f_var(_Bool b) OV;

extern int p_int(int);
extern int p_short(short);
extern int p_var(int, ...);

/* C11 u8"" is char[N] (not char8_t) */
extern int s_u8(char *p) OV;
extern double s_u8(const char *p) OV;

static void test_c11(void)
{
	IS(f_noproto(p_int), int);
	IS(f_short(p_short), double);
	IS(f_var(p_var), double);
	IS(s_u8(u8"abc"), int);
}

/*
 * check-name: overloadable-c11
 * check-command: sparse -std=c11 -Wno-decl $file
 */
