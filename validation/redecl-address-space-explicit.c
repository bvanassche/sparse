/*
 * A redeclaration with typeof() of the same object only inherits the address
 * space, noderef and safe attributes if it does not specify any of them
 * itself. Otherwise a mismatch must be reported.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))
#define __noderef __attribute__((noderef))
#define __safe __attribute__((safe))

extern int __percpu x4;
__noderef typeof(x4) x4;

extern int __safe __noderef x5;
__safe typeof(x5) x5;

struct comp { int a; };
extern struct comp __percpu xc;
typeof(__noderef typeof(xc)) xc;

extern int __percpu xa[4];
__noderef typeof(xa) xa;

extern int __percpu ok6;
__percpu typeof(ok6) ok6;

extern int __safe __noderef ok7;
__safe __noderef typeof(ok7) ok7;

extern int __percpu ok8;
typeof(ok8) ok8;

extern int __percpu oka[4];
typeof(oka) oka;

/*
 * check-name: redecl-address-space-explicit
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
redecl-address-space-explicit.c:11:22: error: symbol 'x4' redeclared with different type (different address spaces):
redecl-address-space-explicit.c:11:22:    int [addressable] [noderef] [toplevel] x4
redecl-address-space-explicit.c:10:21: note: previously declared as:
redecl-address-space-explicit.c:10:21:    int extern [addressable] [noderef] [toplevel] __percpu x4
redecl-address-space-explicit.c:14:19: error: symbol 'x5' redeclared with different type (different modifiers):
redecl-address-space-explicit.c:14:19:    int [addressable] [safe] [toplevel] x5
redecl-address-space-explicit.c:13:29: note: previously declared as:
redecl-address-space-explicit.c:13:29:    int extern [addressable] [noderef] [safe] [toplevel] x5
redecl-address-space-explicit.c:18:30: error: symbol 'xc' redeclared with different type (different address spaces):
redecl-address-space-explicit.c:18:30:    struct comp [addressable] [noderef] [toplevel] xc
redecl-address-space-explicit.c:17:29: note: previously declared as:
redecl-address-space-explicit.c:17:29:    struct comp extern [addressable] [noderef] [toplevel] __percpu xc
redecl-address-space-explicit.c:21:22: error: symbol 'xa' redeclared with different type (different address spaces):
redecl-address-space-explicit.c:21:22:    int [addressable] [noderef] [toplevel] xa[4]
redecl-address-space-explicit.c:20:21: note: previously declared as:
redecl-address-space-explicit.c:20:21:    int extern [addressable] [noderef] [toplevel] __percpu xa[4]
 * check-error-end
 */
