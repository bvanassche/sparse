/*
 * Preamble externs derived from or qualified over redeclared deferred-typeof
 * function typedefs (extern fn_a *g_fp, extern const fp_t g_cfp, extern fn_a *g_arr[2])
 * must inherit the typedef's composite prototype.
 */
int ok_calls(void)
{
	return g_fp(1) + g_cfp(2) + g_arr[0](3);
}

void bad_calls(void)
{
	g_fp(1, 2);
	g_cfp(1, 2);
	g_arr[0](1, 2);
}

/*
 * check-name: preamble-typedef-derived-and-qual
 * check-command: sparse -std=gnu17 -Wno-decl -include preamble-typedef-derived-and-qual.inc $file
 *
 * check-error-start
preamble-typedef-derived-and-qual.c:13:13: error: too many arguments for function g_fp
preamble-typedef-derived-and-qual.c:14:14: error: too many arguments for function g_cfp
preamble-typedef-derived-and-qual.c:15:17: error: too many arguments for function <noident>
 * check-error-end
 */
