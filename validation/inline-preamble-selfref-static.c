int use_selfref_static(void)
{
	return selfref_static_dag() != (void *)0;
}

/*
 * check-name: inline-preamble-selfref-static
 * check-command: sparse -std=gnu23 -Wno-decl -include ./inline-preamble-selfref-static.inc $file
 */
