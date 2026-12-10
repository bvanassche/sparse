/*
 * Taking the address of a non-static C99 inline function through a non-inline
 * file-scope extern declaration (either trailing or forward) must evaluate,
 * expand, and linearize the inline definition regardless of declaration order.
 */
#define __user __attribute__((noderef, address_space(__user)))
extern int lock;

/* Order 1: trailing extern declaration promotes inline definition. */
inline int c99_order1(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
extern int c99_order1(int __user *u);
static int (*p1)(int __user *) = c99_order1;

/* Order 2: leading extern declaration precedes inline definition. */
extern int c99_order2(int __user *u);
inline int c99_order2(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
static int (*p2)(int __user *) = c99_order2;

/* Forward non-inline extern declaration used before inline definition. */
extern int hook(int __user *u);
static int (*p3)(int __user *) = hook;
inline int hook(int __user *u)
{
	__context__(lock, 1);
	return *u;
}

/*
 * check-name: inline-nonstatic-extern-addr-order
 * check-command: sparse -Wdecl -Wcontext $file
 *
 * check-error-start
inline-nonstatic-extern-addr-order.c:10:12: warning: symbol 'c99_order1' was not declared. Should it be static?
inline-nonstatic-extern-addr-order.c:13:17: warning: dereference of noderef expression
inline-nonstatic-extern-addr-order.c:10:12: warning: context imbalance in 'c99_order1' - wrong count at exit
inline-nonstatic-extern-addr-order.c:23:17: warning: dereference of noderef expression
inline-nonstatic-extern-addr-order.c:20:12: warning: context imbalance in 'c99_order2' - wrong count at exit
inline-nonstatic-extern-addr-order.c:33:17: warning: dereference of noderef expression
inline-nonstatic-extern-addr-order.c:30:12: warning: context imbalance in 'hook' - wrong count at exit
 * check-error-end
 */
