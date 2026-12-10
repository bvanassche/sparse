/*
 * An explicit address space, noderef or safe attribute in an external
 * redeclaration with typeof() of the same object must not be replaced by
 * the attributes of the earlier declaration, such that the mismatch is
 * reported.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))
#define __noderef __attribute__((noderef))
#define __safe __attribute__((safe))

struct comp { int a; };
extern struct comp __percpu xc;
extern typeof(__noderef typeof(xc)) xc;

extern int __percpu x4;
extern __noderef typeof(x4) x4;

extern int __safe __noderef x5;
extern __safe typeof(x5) x5;

extern int __percpu xa[4];
extern __noderef typeof(xa) xa;

extern int __percpu ok9;
extern __percpu typeof(ok9) ok9;

extern int __percpu oka[4];
extern typeof(oka) oka;

/*
 * check-name: redecl-address-space-explicit-extern
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
redecl-address-space-explicit-extern.c:13:37: error: symbol 'xc' redeclared with different type (different address spaces):
redecl-address-space-explicit-extern.c:13:37:    struct comp extern [addressable] [noderef] [toplevel] xc
redecl-address-space-explicit-extern.c:12:29: note: previously declared as:
redecl-address-space-explicit-extern.c:12:29:    struct comp extern [addressable] [noderef] [toplevel] __percpu xc
redecl-address-space-explicit-extern.c:16:29: error: symbol 'x4' redeclared with different type (different address spaces):
redecl-address-space-explicit-extern.c:16:29:    int extern [addressable] [noderef] [toplevel] x4
redecl-address-space-explicit-extern.c:15:21: note: previously declared as:
redecl-address-space-explicit-extern.c:15:21:    int extern [addressable] [noderef] [toplevel] __percpu x4
redecl-address-space-explicit-extern.c:19:26: error: symbol 'x5' redeclared with different type (different modifiers):
redecl-address-space-explicit-extern.c:19:26:    int extern [addressable] [safe] [toplevel] x5
redecl-address-space-explicit-extern.c:18:29: note: previously declared as:
redecl-address-space-explicit-extern.c:18:29:    int extern [addressable] [noderef] [safe] [toplevel] x5
redecl-address-space-explicit-extern.c:22:29: error: symbol 'xa' redeclared with different type (different address spaces):
redecl-address-space-explicit-extern.c:22:29:    int extern [addressable] [noderef] [toplevel] xa[4]
redecl-address-space-explicit-extern.c:21:21: note: previously declared as:
redecl-address-space-explicit-extern.c:21:21:    int extern [addressable] [noderef] [toplevel] __percpu xa[4]
 * check-error-end
 */
