/*
 * resolve_pending_block_externs() must not link a block-scope extern
 * declaration whose type depends on a deferred typeof(type-name) into a
 * same_symbol chain that already contains it, since that would create a
 * cycle and make check_duplicates() loop forever.
 */
static inline void vf(void) {}
static inline int vi(void) { return 0; }

static inline void f1(void)
{
	extern void x(void);
	typeof(typeof(vf)) x;
}

void x(void) {}

static inline void f4(void)
{
	extern void w(void);
	typeof(typeof(vf)) w;
}

void w(void);
void w(void) {}

static inline void f2(void)
{
	extern void y(void);
	typeof(typeof(vf)) y;
}

int y(void) { return 0; }

static inline void f3(void)
{
	extern void z(void);
	typeof(typeof(vi)) z;
}

/*
 * check-name: extern-redecl-block-typeof-cycle
 * check-command: sparse -Wno-decl $file
 * check-timeout: 5
 *
 * check-error-start
extern-redecl-block-typeof-cycle.c:33:5: error: symbol 'y' redeclared with different type (different base types):
extern-redecl-block-typeof-cycle.c:33:5:    int extern [addressable] [signed] [toplevel] y( ... )
extern-redecl-block-typeof-cycle.c:30:28: note: previously declared as:
extern-redecl-block-typeof-cycle.c:30:28:    void extern y( ... )
extern-redecl-block-typeof-cycle.c:38:28: error: symbol 'z' redeclared with different type (different base types):
extern-redecl-block-typeof-cycle.c:38:28:    int extern [signed] z( ... )
extern-redecl-block-typeof-cycle.c:37:21: note: previously declared as:
extern-redecl-block-typeof-cycle.c:37:21:    void extern z( ... )
 * check-error-end
 */
