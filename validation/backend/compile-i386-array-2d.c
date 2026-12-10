/*
 * The flattened initializer entries of a multi-dimensional array address
 * leaf elements, so emit_array() must compute spans and emit values per
 * leaf element instead of per row. Elided braces, designators, designated
 * ranges and typedef'd rows must neither clobber neighbor elements nor
 * drop initializers.
 */
typedef int row_t[3];

int a[2][2] = { -1 };
int b[2][3] = { -3 };
int d[2][2] = { 11, 12, 13, 14 };
int e[3][3] = { [0][0] = 21, [2][2] = 22 };
row_t tr[4] = { 51, 52, 53, 54 };
short s[2][3] = { [0][2] = -61, [1][0 ... 2] = 62 };
long long q[2][3] = { -71, [1][0] = 72 };

/*
 * check-name: compile-i386-array-2d
 * check-command: compile --arch=i386 -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*-1$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*12$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*-3$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*20$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*11$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*12$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*13$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*14$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*21$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*28$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*22$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*51$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*54$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*32$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*-61$
 * check-output-pattern(3): ^[[:space:]]*\\.value[[:space:]]*62$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*-71$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*72$
 * check-output-pattern(2): ^[[:space:]]*\\.zero[[:space:]]*16$
 * check-output-pattern(2): ^[[:space:]]*\\.quad
 *
 * check-error-start
backend/compile-i386-array-2d.c:10:17: warning: missing braces around initializer
backend/compile-i386-array-2d.c:11:17: warning: missing braces around initializer
backend/compile-i386-array-2d.c:12:17: warning: missing braces around initializer
backend/compile-i386-array-2d.c:12:25: warning: missing braces around initializer
backend/compile-i386-array-2d.c:14:17: warning: missing braces around initializer
backend/compile-i386-array-2d.c:14:29: warning: missing braces around initializer
backend/compile-i386-array-2d.c:16:23: warning: missing braces around initializer
 * check-error-end
 */
