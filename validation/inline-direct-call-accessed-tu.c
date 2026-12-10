/*
 * Direct inline calls inside a preamble static inline wrapper must be
 * recorded in accessed_syms so taking &wrapper in a later TU still replays
 * and diagnoses the TU's definition of the callee.
 */
static inline int leaf(void)
{
	int *p = 1;
	return (long)p;
}

int (*tu2_p)(void) = &wrapper;

/*
 * check-name: inline-direct-call-accessed-tu
 * check-command: sparse -Wno-decl -include ./inline-direct-call-accessed-tu.inc ./inline-direct-call-accessed-tu-tu1.inc $file
 *
 * check-error-start
inline-direct-call-accessed-tu.c:8:18: warning: incorrect type in initializer (different base types)
inline-direct-call-accessed-tu.c:8:18:    expected int *p
inline-direct-call-accessed-tu.c:8:18:    got int
 * check-error-end
 */
