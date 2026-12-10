/*
 * copy_type() must deep-copy type_accessed_syms on local SYM_STRUCT/SYM_UNION
 * (and members) and SYM_FN (and parameters) so prematurely examined typeof()
 * references to preamble inline functions still replay and diagnose TU bodies.
 */
extern inline int h_struct(void)
{
	int *p = 1;
	return *p;
}

extern inline int h_fn(void)
{
	int *q = 1;
	return *q;
}

int tu_use(void)
{
	return (int)sizeof(char[outer_struct_fn_typeof()]);
}

/*
 * check-name: inline-copy-typeof-struct-fn-tu
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./inline-copy-typeof-struct-fn-tu.inc $file
 *
 * check-error-start
inline-copy-typeof-struct-fn-tu.c:8:18: warning: incorrect type in initializer (different base types)
inline-copy-typeof-struct-fn-tu.c:8:18:    expected int *p
inline-copy-typeof-struct-fn-tu.c:8:18:    got int
inline-copy-typeof-struct-fn-tu.c:14:18: warning: incorrect type in initializer (different base types)
inline-copy-typeof-struct-fn-tu.c:14:18:    expected int *q
inline-copy-typeof-struct-fn-tu.c:14:18:    got int
 * check-error-end
 */
