#define N9 int, int, int, int, int, int, int, int, int

typedef int l3a(N9, int);
typedef int l3b(N9, long);
typedef int l2a(N9, l3a *);
typedef int l2b(N9, l3b *);

static int (*fp)(N9, l2a *) = (int (*)(N9, l2b *))0;

/*
 * check-name: typediff-nested-arguments
 * check-description: The description of a difference between nested
 *	function types must not overflow the buffer it is stored in.
 *
 * check-error-start
typediff-nested-arguments.c:8:32: warning: incorrect type in initializer (incompatible argument 10 (incompatible argument 10 (incompatible argument 10 (different type sizes))))
typediff-nested-arguments.c:8:32:    expected int ( *static [toplevel] fp )( ... )
typediff-nested-arguments.c:8:32:    got int ( * )( ... )
 * check-error-end
 */
