/*
 * Block-scope extern declarations with deferred typeof parameter types must
 * not be diagnosed twice when a conflicting later block-scope extern is
 * checked after deferred resolution.
 */
struct fwd;
typedef typeof(((struct fwd *)0)->x) *t_ptr;

void f1(void)
{
	extern void clash(t_ptr p);
	(void)clash;
}

void f2(void)
{
	extern void clash(double d);
	(void)clash;
}

struct fwd {
	int x;
};

/*
 * check-name: extern-redecl-block-typeof-once
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-typeof-once.c:17:21: error: symbol 'clash' redeclared with different type (incompatible argument 1 (different base types)):
extern-redecl-block-typeof-once.c:17:21:    void extern [addressable] clash( ... )
extern-redecl-block-typeof-once.c:11:21: note: previously declared as:
extern-redecl-block-typeof-once.c:11:21:    void extern [addressable] clash( ... )
 * check-error-end
 */
