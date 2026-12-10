/*
 * Each translation unit of a multi-TU compile invocation must emit its own
 * instance of the static functions defined in the -include preamble, and
 * that instance must refer to the static objects and functions of that
 * translation unit.
 */
static int ps_hook(void)
{
	return 2;
}
int ps_get2(void)
{
	return ps_fn();
}
int (*ps_ptr2)(void) = ps_inl;
int (*ps_rptr2)(void) = ps_reinl;

/*
 * check-name: compile-i386-multi-tu-preamble-static-fn
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-multi-tu-preamble-static-fn.inc ./backend/compile-i386-multi-tu-preamble-static-fn-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^ps_leaf\\.1:$
 * check-output-pattern(1): ^ps_leaf\\.2:$
 * check-output-pattern(1): ^ps_fn\\.1:$
 * check-output-pattern(1): ^ps_fn\\.2:$
 * check-output-pattern(1): ^ps_inl\\.1:$
 * check-output-pattern(1): ^ps_inl\\.2:$
 * check-output-pattern(1): ^ps_reinl\\.1:$
 * check-output-pattern(1): ^ps_reinl\\.2:$
 * check-output-pattern(2): call[[:space:]]*ps_hook\\.1$
 * check-output-pattern(2): call[[:space:]]*ps_hook\\.2$
 * check-output-pattern(1): call[[:space:]]*ps_leaf\\.1$
 * check-output-pattern(1): call[[:space:]]*ps_leaf\\.2$
 * check-output-pattern(2): call[[:space:]]*ps_fn\\.1$
 * check-output-pattern(2): call[[:space:]]*ps_fn\\.2$
 * check-output-contains: incl[[:space:]]*ps_cnt\\.1$
 * check-output-contains: incl[[:space:]]*ps_cnt\\.2$
 * check-output-pattern(1): ^\\.LS[0-9a-fx]*:$
 * check-output-pattern(1): ^\\.LS[0-9a-fx]*\\.2:$
 * check-output-contains: \\.long[[:space:]]*ps_inl\\.1$
 * check-output-contains: \\.long[[:space:]]*ps_inl\\.2$
 * check-output-contains: \\.long[[:space:]]*ps_reinl\\.1$
 * check-output-contains: \\.long[[:space:]]*ps_reinl\\.2$
 */
