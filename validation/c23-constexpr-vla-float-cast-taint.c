/*
 * Comma-tainted floating-point expressions cast to integer or _Bool must
 * preserve Taint_comma so C23 constexpr and _Generic still treat them as VLA.
 */
static void f(void)
{
	constexpr int c_int[(int)(0, 4.0)] = { 0 };
	constexpr int c_bool[(_Bool)(0, 4.0)] = { 0 };
	(void)c_int;
	(void)c_bool;
}

int g_int = _Generic(0, int[(int)(0, 4.0)]: 1, default: 0);
int g_bool = _Generic(0, int[(_Bool)(0, 4.0)]: 1, default: 0);

/*
 * check-name: c23-constexpr-vla-float-cast-taint
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-vla-float-cast-taint.c:7:23: error: constexpr variable 'c_int' cannot have variably modified type
c23-constexpr-vla-float-cast-taint.c:8:23: error: constexpr variable 'c_bool' cannot have variably modified type
c23-constexpr-vla-float-cast-taint.c:13:25: error: variable length array type in generic selection
c23-constexpr-vla-float-cast-taint.c:14:26: error: variable length array type in generic selection
 * check-error-end
 */
