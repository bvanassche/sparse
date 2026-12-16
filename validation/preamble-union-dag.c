int use_dag(void)
{
	return sizeof(g_dag) > 0;
}

/*
 * check-name: preamble-union-dag
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-union-dag.inc $file
 */
