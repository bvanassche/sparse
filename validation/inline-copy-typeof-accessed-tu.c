/*
 * copy_type() SYM_NODE must preserve type_accessed_syms recorded on a
 * preamble-examined SYM_TYPEOF that was mutated in place to SYM_NODE when
 * referencing a body-local incomplete struct.
 */
extern inline int h_init(void)
{
	int *p = 1;
	return *p;
}

int tu2(void)
{
	return (int)sizeof(char[outer_local_typeof()]);
}

/*
 * check-name: inline-copy-typeof-accessed-tu
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./inline-copy-typeof-accessed-tu.inc $file
 *
 * check-error-start
inline-copy-typeof-accessed-tu.c:8:18: warning: incorrect type in initializer (different base types)
inline-copy-typeof-accessed-tu.c:8:18:    expected int *p
inline-copy-typeof-accessed-tu.c:8:18:    got int
 * check-error-end
 */
