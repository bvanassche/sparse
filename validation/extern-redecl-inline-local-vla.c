/*
 * Block-scope extern declarations inside an inline function body that
 * reference the enclosing inline function's locals or parameters are
 * context-dependent: deferred duplicate checks must not evaluate them on the
 * un-cloned inline_stmt (avoiding duplicate -Wvla on called inline functions
 * and spurious -Wvla on uncalled preamble inline functions). Non-local block
 * extern conflicts inside inline bodies are still checked.
 */
static inline void used_vla(int n)
{
	int a[n];
	extern int f_used(int (*p)[sizeof(a)]);
	extern int f_used(int (*p)[sizeof(a)]);
	(void)f_used;
}

static inline void unused_nonlocal_conflict(void)
{
	extern int f_conflict(void);
	extern double f_conflict(void);
	(void)f_conflict;
}

void caller(int n)
{
	used_vla(n);
}

/*
 * check-name: extern-redecl-inline-local-vla
 * check-command: sparse -std=gnu11 -Wno-decl -Wvla -include ./extern-redecl-inline-local-vla.inc $file
 *
 * check-error-start
extern-redecl-inline-local-vla.c:20:23: error: symbol 'f_conflict' redeclared with different type (different base types):
extern-redecl-inline-local-vla.c:20:23:    double extern f_conflict( ... )
extern-redecl-inline-local-vla.c:19:20: note: previously declared as:
extern-redecl-inline-local-vla.c:19:20:    int extern [signed] f_conflict( ... )
extern-redecl-inline-local-vla.c:11:15: warning: Variable length array is used.
extern-redecl-inline-local-vla.c:13:36: warning: Variable length array is used.
extern-redecl-inline-local-vla.c:12:36: warning: Variable length array is used.
 * check-error-end
 */
