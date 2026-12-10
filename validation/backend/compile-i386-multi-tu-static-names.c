/*
 * compile writes the output of all translation units to a single assembler
 * file. Objects and functions with internal linkage that have the same name
 * in different translation units must get different assembler names.
 */
static int sn_obj;
static int sn_arr[2] = { 3, 4 };
static int sn_fn(void)
{
	return sn_obj + sn_arr[1];
}
int sn_get2(void)
{
	return sn_fn();
}

/*
 * check-name: compile-i386-multi-tu-static-names
 * check-command: compile --arch=i386 -Wno-decl ./backend/compile-i386-multi-tu-static-names-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^sn_fn\\.1:$
 * check-output-pattern(1): ^sn_fn\\.2:$
 * check-output-pattern(1): ^sn_arr\\.1:$
 * check-output-pattern(1): ^sn_arr\\.2:$
 * check-output-pattern(1): \\.comm[[:space:]]*sn_obj\\.1,4,4
 * check-output-pattern(1): \\.comm[[:space:]]*sn_obj\\.2,4,4
 * check-output-pattern(1): call[[:space:]]*sn_fn\\.1$
 * check-output-pattern(1): call[[:space:]]*sn_fn\\.2$
 * check-output-pattern(1): movl[[:space:]]*sn_obj\\.1,
 * check-output-pattern(1): movl[[:space:]]*sn_obj\\.2,
 * check-output-pattern(1): movl[[:space:]]*\\$sn_arr\\.1,
 * check-output-pattern(1): movl[[:space:]]*\\$sn_arr\\.2,
 */
