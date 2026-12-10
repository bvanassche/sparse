/*
 * A static const aggregate initialized in a -include preamble must keep its
 * lowered EXPR_POS offsets consistent when the main TU completes a referenced
 * C23 fixed-type enum with aligned(N).
 */
enum late_e : unsigned char { LATE_A = 1 } __attribute__((aligned(4)));

int tu2_ok(void)
{
	return 100 / (g_sb.e - 99);
}

int tu2_div0(void)
{
	return 100 / (g_sb.e - 4);
}

/*
 * check-name: reexam-init-freeze-include
 * check-command: sparse -std=gnu23 -Wno-decl -include ./reexam-init-freeze-include.inc $file
 *
 * check-error-start
reexam-init-freeze-include.c:15:20: warning: division by zero
 * check-error-end
 */
