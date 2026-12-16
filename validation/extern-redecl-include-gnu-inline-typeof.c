int tu_dummy(void)
{
	return 0;
}

/*
 * check-name: extern-redecl-include-gnu-inline-typeof
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./extern-redecl-include-gnu-inline-typeof.inc $file
 *
 * check-output-ignore
 * check-output-contains: pre_fn:
 * check-output-contains: pre_fn_rev:
 */
