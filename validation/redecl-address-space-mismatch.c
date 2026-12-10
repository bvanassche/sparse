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

extern int __attribute__((noderef)) nd_mismatch;
int nd_mismatch;

extern int * __attribute__((safe)) safe_mismatch;
int *safe_mismatch;

extern int __percpu comma_unqual_x;
typeof_unqual(comma_unqual_x) comma_unqual_y, comma_unqual_x;

extern int __percpu td_typeof_x;
typedef typeof(td_typeof_x) td_typeof_t;
td_typeof_t td_typeof_x;

extern int __percpu td_typeof_ex_x;
typedef typeof(td_typeof_ex_x) td_typeof_ex_t;
enum { TD_TYPEOF_EX_SZ = sizeof(td_typeof_ex_t) };
td_typeof_ex_t td_typeof_ex_x;

extern int __percpu td_chain_x;
typedef typeof(td_chain_x) td_chain_t1;
typedef td_chain_t1 td_chain_t2;
td_chain_t2 td_chain_x;

extern int __attribute__((noderef)) td_nd_x;
typedef typeof(td_nd_x) td_nd_t;
td_nd_t td_nd_x;

extern int * __attribute__((safe)) td_safe_x;
typedef typeof(td_safe_x) td_safe_t;
td_safe_t td_safe_x;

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
redecl-address-space-mismatch.c:24:12:    void extern [addressable] [noderef] [toplevel] fn( ... )
redecl-address-space-mismatch.c:23:15: note: previously declared as:
redecl-address-space-mismatch.c:23:15:    void extern [addressable] [noderef] [toplevel] __percpu fn( ... )
redecl-address-space-mismatch.c:28:19: error: symbol 'typeof_fn' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:28:19:    void extern [addressable] [toplevel] typeof_fn( ... )
redecl-address-space-mismatch.c:27:27: note: previously declared as:
redecl-address-space-mismatch.c:27:27:    void extern [addressable] [noderef] [toplevel] __percpu typeof_fn( ... )
redecl-address-space-mismatch.c:32:27: error: symbol 'typedef_typeof_fn' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:32:27:    void extern [addressable] [toplevel] typedef_typeof_fn( ... )
redecl-address-space-mismatch.c:31:25: note: previously declared as:
redecl-address-space-mismatch.c:31:25:    void extern [addressable] [noderef] [toplevel] [usertype] __percpu typedef_typeof_fn( ... )
redecl-address-space-mismatch.c:36:25: error: symbol 'deref_typeof_fn' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:36:25:    void extern [addressable] [toplevel] deref_typeof_fn( ... )
redecl-address-space-mismatch.c:35:29: note: previously declared as:
redecl-address-space-mismatch.c:35:29:    void extern [addressable] [noderef] [toplevel] __percpu deref_typeof_fn( ... )
redecl-address-space-mismatch.c:39:5: error: symbol 'nd_mismatch' redeclared with different type (different modifiers):
redecl-address-space-mismatch.c:39:5:    int [addressable] [toplevel] nd_mismatch
redecl-address-space-mismatch.c:38:37: note: previously declared as:
redecl-address-space-mismatch.c:38:37:    int extern [addressable] [noderef] [toplevel] nd_mismatch
redecl-address-space-mismatch.c:42:5: error: symbol 'safe_mismatch' redeclared with different type (different modifiers):
redecl-address-space-mismatch.c:42:5:    int *[addressable] [toplevel] safe_mismatch
redecl-address-space-mismatch.c:41:12: note: previously declared as:
redecl-address-space-mismatch.c:41:12:    int *extern [addressable] [safe] [toplevel] safe_mismatch
redecl-address-space-mismatch.c:45:47: error: symbol 'comma_unqual_x' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:45:47:    int [addressable] [toplevel] comma_unqual_x
redecl-address-space-mismatch.c:44:21: note: previously declared as:
redecl-address-space-mismatch.c:44:21:    int extern [addressable] [noderef] [toplevel] __percpu comma_unqual_x
redecl-address-space-mismatch.c:49:13: error: symbol 'td_typeof_x' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:49:13:    int [addressable] [toplevel] [usertype] td_typeof_x
redecl-address-space-mismatch.c:47:21: note: previously declared as:
redecl-address-space-mismatch.c:47:21:    int extern [addressable] [noderef] [toplevel] __percpu td_typeof_x
redecl-address-space-mismatch.c:54:16: error: symbol 'td_typeof_ex_x' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:54:16:    int [addressable] [toplevel] [usertype] td_typeof_ex_x
redecl-address-space-mismatch.c:51:21: note: previously declared as:
redecl-address-space-mismatch.c:51:21:    int extern [addressable] [noderef] [toplevel] __percpu td_typeof_ex_x
redecl-address-space-mismatch.c:59:13: error: symbol 'td_chain_x' redeclared with different type (different address spaces):
redecl-address-space-mismatch.c:59:13:    int [addressable] [toplevel] [usertype] td_chain_x
redecl-address-space-mismatch.c:56:21: note: previously declared as:
redecl-address-space-mismatch.c:56:21:    int extern [addressable] [noderef] [toplevel] __percpu td_chain_x
redecl-address-space-mismatch.c:63:9: error: symbol 'td_nd_x' redeclared with different type (different modifiers):
redecl-address-space-mismatch.c:63:9:    int [addressable] [toplevel] [usertype] td_nd_x
redecl-address-space-mismatch.c:61:37: note: previously declared as:
redecl-address-space-mismatch.c:61:37:    int extern [addressable] [noderef] [toplevel] td_nd_x
redecl-address-space-mismatch.c:67:11: error: symbol 'td_safe_x' redeclared with different type (different modifiers):
redecl-address-space-mismatch.c:67:11:    int *[addressable] [toplevel] [usertype] td_safe_x
redecl-address-space-mismatch.c:65:12: note: previously declared as:
redecl-address-space-mismatch.c:65:12:    int *extern [addressable] [safe] [toplevel] td_safe_x
 * check-error-end
 */
