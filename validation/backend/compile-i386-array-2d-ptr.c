/*
 * Address, string literal and character row initializers of
 * multi-dimensional global and function-local static arrays, including
 * designated ranges of rows, must be emitted per leaf element and per row,
 * and __func__, __FUNCTION__ and
 * __PRETTY_FUNCTION__ must be emitted on demand when a function-local
 * static pointer array takes their address.
 */
int gx = 10, gy = 20;
int *p2d[2][2] = { [0][0] = &gx, [1][1] = &gy };
const char *s2d[2][2] = { [0][1] = "hi", [1][0] = "lo" };
int *pr[2][2] = { [0 ... 1][1] = &gy };
char c2d[2][4] = { "ab", "cd" };
char c3[2][4] = { "ef", "gh", [0][1] = 'Z' };
char c4[2][2][3] = { [1][0] = "ij" };
__WCHAR_TYPE__ w2d[2][3] = { L"mn", L"o" };
int r[2][2] = { [0 ... 1][1] = 31 };
int r3[2][2][2] = { [0 ... 1][1][0 ... 1] = 41, [1][1][1] = 42 };
char cr[3][4] = { [2] = "xy", [0 ... 1] = "q" };

int get_local(int i)
{
	static int la[2][2] = { -77 };

	return la[0][i];
}

const char *get_func_arr(int i)
{
	static const char *fa[] = { __func__, __FUNCTION__, __func__ + 1 };

	return fa[i];
}

const char *get_pretty_arr(int i)
{
	static const char *pa[2][1] = { [1][0] = __PRETTY_FUNCTION__ };

	return pa[i][0];
}

/*
 * check-name: compile-i386-array-2d-ptr
 * check-command: compile --arch=i386 -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*gx$
 * check-output-pattern(3): ^[[:space:]]*\\.long[[:space:]]*gy$
 * check-output-pattern(3): ^[[:space:]]*\\.zero[[:space:]]*8$
 * check-output-pattern(1): \\.string[[:space:]]*"hi"$
 * check-output-pattern(1): \\.string[[:space:]]*"lo"$
 * check-output-pattern(5): ^[[:space:]]*\\.long[[:space:]]*\\.L[0-9][0-9]*$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*\\.L[0-9][0-9]*+1$
 * check-output-pattern(1): \\.string[[:space:]]*"ab"$
 * check-output-pattern(1): \\.string[[:space:]]*"cd"$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*101$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*90$
 * check-output-pattern(1): \\.string[[:space:]]*"gh"$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*6$
 * check-output-pattern(1): \\.string[[:space:]]*"ij"$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*109$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*110$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*111$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*-77$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*12$
 * check-output-pattern(2): \\.string[[:space:]]*"get_func_arr"$
 * check-output-pattern(1): \\.string[[:space:]]*"get_pretty_arr"$
 * check-output-pattern(2): ^[[:space:]]*\\.long[[:space:]]*31$
 * check-output-pattern(3): ^[[:space:]]*\\.long[[:space:]]*41$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*42$
 * check-output-pattern(2): \\.string[[:space:]]*"q"$
 * check-output-pattern(1): \\.string[[:space:]]*"xy"$
 * check-output-excludes: ^[[:space:]]*\\.quad
 *
 * check-error-start
backend/compile-i386-array-2d-ptr.c:23:33: warning: missing braces around initializer
 * check-error-end
 */
