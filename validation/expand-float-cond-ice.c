/*
 * Conditionals whose condition is an arithmetic or address constant that is
 * not an integer constant expression (e.g., logical or comparison operations
 * on floating-point constants, or pointer/nullptr constants) remain valid
 * arithmetic constant expressions for static initializers, but must not
 * qualify as integer constant expressions.
 */

static int ok_not = (!0.0 ? 1 : 2);
static int ok_and = ((0.0 && 1) ? 1 : 2);
static int ok_or = ((1.0 || 0) ? 1 : 2);
static int ok_cmp = ((1.0 == 1.0) ? 1 : 2);
static int ok_null = ((void *)0 ? 1 : 2);
constexpr int ok_ice = (1 ? 1 : 2);

static int bad1[] = {
	[(!0.0 ? 1 : 2)] = 0,
};
static int bad2[] = {
	[((0.0 && 1) ? 1 : 2)] = 0,
};
static int bad3[] = {
	[((1.0 || 0) ? 1 : 2)] = 0,
};
_Static_assert((!0.0 ? 1 : 2) == 1, "not float cond is not ICE");
_Static_assert(((1.0 && 1) ? 1 : 2) == 1, "and float cond is not ICE");
constexpr int c1 = (!0.0 ? 1 : 2);
constexpr int c2 = ((1.0 && 1) ? 1 : 2);

/*
 * A conditional expression whose result has a floating-point type is not an
 * integer constant expression, even if the selected operand is one.
 */
constexpr int m_tern = ((0 ? 2.0 : 3) ? 1 : 2);
constexpr int m_and = ((0 ? 2.0 : 3) && 1);
constexpr int m_or = ((0 ? 2.0 : 3) || 0);
constexpr int m_elvis_and = ((1 ?: 2.0) && 1);
constexpr int m_not = !(0 ? 2.0 : 3);
_Static_assert(((0 ? 2.0 : 3) ? 1 : 2) == 1, "mixed cond is not ICE");
static int bad4[] = {
	[((0 ? 2.0 : 3) ? 1 : 2)] = 0,
};
constexpr int ok_ice1 = (1 ? 2 : 3);
constexpr int ok_ice2 = (sizeof(int) ? 2 : 3);
constexpr int ok_ice3 = (0 ? (int)2.0 : 3);
_Static_assert(((1 ? 2 : 3) ? 1 : 2) == 1, "int cond is ICE");
static int ok_arr[] = {
	[((sizeof(int) ? 2 : 3) ? 1 : 2)] = 0,
};
static int ok_init_mixed = ((0 ? 2.0 : 3) ? 1 : 2);

/*
 * check-name: expand-float-cond-ice
 * check-command: sparse -std=c23 -Wno-decl -Wconstexpr-not-const $file
 *
 * check-error-start
expand-float-cond-ice.c:17:18: error: bad integer constant expression
expand-float-cond-ice.c:20:28: error: bad integer constant expression
expand-float-cond-ice.c:23:24: error: bad integer constant expression
expand-float-cond-ice.c:25:31: error: bad integer constant expression
expand-float-cond-ice.c:25:31: error: static assertion failed: "not float cond is not ICE"
expand-float-cond-ice.c:26:37: error: bad integer constant expression
expand-float-cond-ice.c:26:37: error: static assertion failed: "and float cond is not ICE"
expand-float-cond-ice.c:39:40: error: bad integer constant expression
expand-float-cond-ice.c:39:40: error: static assertion failed: "mixed cond is not ICE"
expand-float-cond-ice.c:41:27: error: bad integer constant expression
expand-float-cond-ice.c:27:26: error: constexpr integer initializer is not an integer constant expression
expand-float-cond-ice.c:28:32: error: constexpr integer initializer is not an integer constant expression
expand-float-cond-ice.c:34:39: error: constexpr integer initializer is not an integer constant expression
expand-float-cond-ice.c:35:38: error: constexpr integer initializer is not an integer constant expression
expand-float-cond-ice.c:36:37: error: constexpr integer initializer is not an integer constant expression
expand-float-cond-ice.c:37:41: error: constexpr integer initializer is not an integer constant expression
expand-float-cond-ice.c:38:23: error: constexpr integer initializer is not an integer constant expression
 * check-error-end
 */
