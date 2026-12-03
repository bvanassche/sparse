/*
 * Only a redeclaration of an object with typeof() of that object inherits
 * the address space of an earlier declaration. A redeclaration that omits
 * the address space must be reported, also if it is a typedef, if the
 * operand of typeof() is another expression or if a function is redeclared.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))
#define __user __attribute__((noderef, address_space(__user)))

extern int __percpu counter;
int counter;

typedef int __user u_t;
typedef int u_t;

int __percpu other_object;
int plain;
typeof(plain) other_object;

int __percpu other_expr;
typeof(other_expr + 0) other_expr;

void __percpu fn(void);
typeof(fn) fn;

void g(void);
extern typeof(g) __percpu typeof_fn;
typeof(typeof_fn) typeof_fn;

typedef typeof(g) fn_ty_t;
extern fn_ty_t __percpu typedef_typeof_fn;
typeof(typedef_typeof_fn) typedef_typeof_fn;

void (*fp)(void);
extern typeof(*fp) __percpu deref_typeof_fn;
typeof(deref_typeof_fn) deref_typeof_fn;

/*
 * check-name: redecl-address-space-mismatch
 *
 * check-error-start
redecl-address-space-mismatch.c:14:13: error: symbol 'u_t' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:14:13:    int [usertype] u_t
redecl-address-space-mismatch.c:13:20: note: previously declared as:
redecl-address-space-mismatch.c:13:20:    int [noderef] [usertype] __user u_t
redecl-address-space-mismatch.c:11:5: error: symbol 'counter' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:11:5:    int [addressable] [toplevel] counter
redecl-address-space-mismatch.c:10:21: note: previously declared as:
redecl-address-space-mismatch.c:10:21:    int extern [addressable] [noderef] [toplevel] __percpu counter
redecl-address-space-mismatch.c:18:15: error: symbol 'other_object' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:18:15:    int [addressable] [toplevel] other_object
redecl-address-space-mismatch.c:16:14: note: previously declared as:
redecl-address-space-mismatch.c:16:14:    int [addressable] [noderef] [toplevel] __percpu other_object
redecl-address-space-mismatch.c:21:24: error: symbol 'other_expr' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:21:24:    int [addressable] [toplevel] other_expr
redecl-address-space-mismatch.c:20:14: note: previously declared as:
redecl-address-space-mismatch.c:20:14:    int [addressable] [noderef] [toplevel] __percpu other_expr
redecl-address-space-mismatch.c:24:12: error: symbol 'fn' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:24:12:    void [addressable] [noderef] [toplevel] fn( ... )
redecl-address-space-mismatch.c:23:15: note: previously declared as:
redecl-address-space-mismatch.c:23:15:    void extern [addressable] [noderef] [toplevel] __percpu fn( ... )
redecl-address-space-mismatch.c:28:19: error: symbol 'typeof_fn' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:28:19:    void [addressable] [toplevel] typeof_fn( ... )
redecl-address-space-mismatch.c:27:27: note: previously declared as:
redecl-address-space-mismatch.c:27:27:    void extern [addressable] [noderef] [toplevel] __percpu typeof_fn( ... )
redecl-address-space-mismatch.c:32:27: error: symbol 'typedef_typeof_fn' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:32:27:    void [addressable] [toplevel] typedef_typeof_fn( ... )
redecl-address-space-mismatch.c:31:25: note: previously declared as:
redecl-address-space-mismatch.c:31:25:    void extern [addressable] [noderef] [toplevel] [usertype] __percpu typedef_typeof_fn( ... )
redecl-address-space-mismatch.c:36:25: error: symbol 'deref_typeof_fn' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:36:25:    void [addressable] [toplevel] deref_typeof_fn( ... )
redecl-address-space-mismatch.c:35:29: note: previously declared as:
redecl-address-space-mismatch.c:35:29:    void extern [addressable] [noderef] [toplevel] __percpu deref_typeof_fn( ... )
 * check-error-end
 */
