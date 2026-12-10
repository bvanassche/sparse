/*
 * A bare inline redeclaration promotes a preamble extern inline
 * __attribute__((gnu_inline)) definition to an external definition, whether
 * it precedes or follows taking the address of the function. Both orders
 * must emit -Wdecl and diagnose the body of the definition, also in a later
 * translation unit of a multi-TU run.
 */
inline __attribute__((gnu_inline)) int foo_b(int __user *u);
static int (*pb)(int __user *) = foo_b;

static int (*pa)(int __user *) = foo_a;
inline __attribute__((gnu_inline)) int foo_a(int __user *u);

/*
 * check-name: gnu-inline-wdecl-promo-order-tu
 * check-command: sparse -Wdecl -Wcontext -include ./gnu-inline-wdecl-promo-order.inc ./gnu-inline-wdecl-promo-order-tu1.inc $file
 *
 * check-error-start
gnu-inline-wdecl-promo-order-tu.c: note: in included file (through builtin):
./gnu-inline-wdecl-promo-order.inc:3:47: warning: symbol 'foo_b' was not declared. Should it be static?
./gnu-inline-wdecl-promo-order.inc:8:47: warning: symbol 'foo_a' was not declared. Should it be static?
./gnu-inline-wdecl-promo-order.inc:6:17: warning: dereference of noderef expression
./gnu-inline-wdecl-promo-order.inc:3:47: warning: context imbalance in 'foo_b' - wrong count at exit
./gnu-inline-wdecl-promo-order.inc:11:17: warning: dereference of noderef expression
./gnu-inline-wdecl-promo-order.inc:8:47: warning: context imbalance in 'foo_a' - wrong count at exit
 * check-error-end
 */
