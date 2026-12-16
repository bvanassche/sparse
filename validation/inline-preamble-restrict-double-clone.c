extern bw_t g;

static inline int cmp(void)
{
	bw_t a = g;

	return a == g;
}

int f(void)
{
	return cmp();
}

/*
 * check-name: inline-preamble-restrict-double-clone
 * check-command: sparse -Wbitwise -Wno-decl -include inline-preamble-restrict-double-clone.inc $file
 */
