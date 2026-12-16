/*
 * evaluate_expression() must clone preamble EXPR_VALUE bitwise types in TU0
 * as well as TU1+ so preamble static initializers do not mismatch TU0's
 * cloned bw_t or prematurely resolve the shared preamble SYM_RESTRICT.
 */
enum __attribute__((aligned(16))) G : unsigned char;

_Static_assert(sizeof(bw_t) == 8, "TU1 8");
_Static_assert(sizeof(g_val) == 2, "TU0 static g_val stays short");

bw_t f(bw_t x)
{
	return x | A;
}

/*
 * check-name: preamble-tu0-enum-value-clone
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-tu0-enum-value-clone.inc $file
 */
