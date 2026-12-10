/*
 * A static compound literal in a preamble static inline function is a single
 * object per translation unit. Each translation unit must emit one data
 * object for it, shared by the preamble caller and inline call sites.
 */
int t2(void)
{
	return (pre_caller_i() == pre_get_i()) +
	       (pre_caller_a() == pre_get_a());
}

/*
 * check-name: compile-i386-multi-tu-preamble-static-compound-literal
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl -include backend/compile-i386-multi-tu-preamble-static-compound-literal.inc backend/compile-i386-multi-tu-preamble-static-compound-literal-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): \\.long[[:space:]]*10$
 * check-output-pattern(2): \\.long[[:space:]]*30$
 * check-output-pattern(2): \\.long[[:space:]]*40$
 * check-output-pattern(2): ^t[12]:$
 * check-output-pattern(2): ^pre_caller_i\\.[12]:$
 * check-output-pattern(2): ^pre_caller_a\\.[12]:$
 */
