/*
 * An explicit address space, noderef or safe attribute in a nested
 * typeof(type-name) of the redeclared object, e.g.
 * 'extern typeof(__noderef typeof(x)) x;', must not be replaced by the
 * attributes of the earlier declaration, also not if examining the nested
 * typeof() is deferred because the type is an incomplete struct type.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))
#define __noderef __attribute__((noderef))
#define __safe __attribute__((safe))

struct fwd1;
extern struct fwd1 __percpu x1;
extern typeof(__noderef typeof(x1)) x1;
struct fwd1 { int a; };

struct fwd2;
extern struct fwd2 __safe __noderef x2;
extern typeof(__safe typeof(x2)) x2;
struct fwd2 { int a; };

struct fwd3;
extern struct fwd3 __percpu x3;
extern typeof(__safe typeof(x3)) x3;
struct fwd3 { int a; };

struct fwd4;
extern struct fwd4 __percpu xf4;
typeof(__noderef typeof(xf4)) xf4;
struct fwd4 { int a; };

struct fwd5;
extern struct fwd5 __safe __noderef xf5;
typeof(__safe typeof(xf5)) xf5;
struct fwd5 { int a; };

struct fwd6;
extern struct fwd6 __percpu xf6;
typeof(__safe typeof(xf6)) xf6;
struct fwd6 { int a; };

struct fwd7;
extern struct fwd7 __percpu ok7;
extern typeof(typeof(ok7)) ok7;
struct fwd7 { int a; };

/*
 * check-name: typeof-nested-explicit-qual
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
typeof-nested-explicit-qual.c:29:31: error: symbol 'xf4' redeclared with different type (different address spaces):
typeof-nested-explicit-qual.c:29:31:    struct fwd4 [addressable] [noderef] [toplevel] xf4
typeof-nested-explicit-qual.c:28:29: note: previously declared as:
typeof-nested-explicit-qual.c:28:29:    struct fwd4 extern [addressable] [noderef] [toplevel] __percpu xf4
typeof-nested-explicit-qual.c:34:28: error: symbol 'xf5' redeclared with different type (different modifiers):
typeof-nested-explicit-qual.c:34:28:    struct fwd5 [addressable] [safe] [toplevel] xf5
typeof-nested-explicit-qual.c:33:37: note: previously declared as:
typeof-nested-explicit-qual.c:33:37:    struct fwd5 extern [addressable] [noderef] [safe] [toplevel] xf5
typeof-nested-explicit-qual.c:39:28: error: symbol 'xf6' redeclared with different type (different address spaces):
typeof-nested-explicit-qual.c:39:28:    struct fwd6 [addressable] [safe] [toplevel] xf6
typeof-nested-explicit-qual.c:38:29: note: previously declared as:
typeof-nested-explicit-qual.c:38:29:    struct fwd6 extern [addressable] [noderef] [toplevel] __percpu xf6
typeof-nested-explicit-qual.c:14:37: error: symbol 'x1' redeclared with different type (different address spaces):
typeof-nested-explicit-qual.c:14:37:    struct fwd1 extern [addressable] [noderef] [toplevel] x1
typeof-nested-explicit-qual.c:13:29: note: previously declared as:
typeof-nested-explicit-qual.c:13:29:    struct fwd1 extern [addressable] [noderef] [toplevel] __percpu x1
typeof-nested-explicit-qual.c:19:34: error: symbol 'x2' redeclared with different type (different modifiers):
typeof-nested-explicit-qual.c:19:34:    struct fwd2 extern [addressable] [safe] [toplevel] x2
typeof-nested-explicit-qual.c:18:37: note: previously declared as:
typeof-nested-explicit-qual.c:18:37:    struct fwd2 extern [addressable] [noderef] [safe] [toplevel] x2
typeof-nested-explicit-qual.c:24:34: error: symbol 'x3' redeclared with different type (different address spaces):
typeof-nested-explicit-qual.c:24:34:    struct fwd3 extern [addressable] [safe] [toplevel] x3
typeof-nested-explicit-qual.c:23:29: note: previously declared as:
typeof-nested-explicit-qual.c:23:29:    struct fwd3 extern [addressable] [noderef] [toplevel] __percpu x3
 * check-error-end
 */
