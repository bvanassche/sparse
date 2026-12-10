/*
 * Taking the address of a gnu_inline function through a trailing non-inline
 * extern declaration (both in-TU and from a -include preamble in a later TU)
 * must forward to the inline definition and diagnose its body.
 */
extern inline __attribute__((gnu_inline)) int gi_p(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
inline __attribute__((gnu_inline)) int gi_p(int __user *u);
extern int gi_p(int __user *u);
static int (*p_gi_p)(int __user *) = gi_p;

extern inline __attribute__((gnu_inline)) int gi_u(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
extern int gi_u(int __user *u);
static int (*p_gi_u)(int __user *) = gi_u;

inline __attribute__((gnu_inline)) int gi_pre_p(int __user *u);
extern int gi_pre_p(int __user *u);
static int (*p_gi_pre)(int __user *) = gi_pre_p;

/*
 * check-name: gnu-inline-wdecl-promo-extern-addr
 * check-command: sparse -Wno-decl -Wcontext -include ./gnu-inline-wdecl-promo-extern-addr.inc ./gnu-inline-wdecl-promo-extern-addr-tu1.inc $file
 *
 * check-error-start
gnu-inline-wdecl-promo-extern-addr.c:9:17: warning: dereference of noderef expression
gnu-inline-wdecl-promo-extern-addr.c:6:47: warning: context imbalance in 'gi_p' - wrong count at exit
gnu-inline-wdecl-promo-extern-addr.c:18:17: warning: dereference of noderef expression
gnu-inline-wdecl-promo-extern-addr.c:15:47: warning: context imbalance in 'gi_u' - wrong count at exit
gnu-inline-wdecl-promo-extern-addr.c: note: in included file (through builtin):
./gnu-inline-wdecl-promo-extern-addr.inc:7:17: warning: dereference of noderef expression
./gnu-inline-wdecl-promo-extern-addr.inc:4:47: warning: context imbalance in 'gi_pre_p' - wrong count at exit
 * check-error-end
 */
