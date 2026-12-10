/*
 * Non-preamble global_scope symbols declared in an earlier translation unit
 * must not be returned by lookup_symbol() in a later translation unit.
 */
int use_earlier(void)
{
	return g_only_in_tu1;
}

/*
 * check-name: lookup-earlier-tu-isolation
 * check-command: sparse -Wno-decl lookup-earlier-tu-isolation-tu1.inc $file
 *
 * check-error-start
lookup-earlier-tu-isolation.c:7:16: error: undefined identifier 'g_only_in_tu1'
 * check-error-end
 */
