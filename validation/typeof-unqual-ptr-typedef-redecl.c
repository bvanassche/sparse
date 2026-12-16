/*
 * Verify attach_typedef_user() does not propagate typeof_unqual_resolved
 * across SYM_PTR or SYM_FN indirections, so typedef redeclarations preserve
 * const, _Atomic, and address-space qualifiers behind pointers while
 * typeof_unqual(T) still strips top-level qualifiers.
 */
#define __user __attribute__((noderef, address_space(__user)))

extern const int gx;
typedef typeof(gx) ci_t;
typedef typeof_unqual(ci_t) ci_u_t;
typedef typeof_unqual(ci_t *) cip_t;
typedef typeof_unqual(ci_t **) cipp_t;
typedef const int ci_t;

extern _Atomic int gax;
typedef typeof(gax) ai_t;
typedef typeof_unqual(ai_t *) aip_t;
typedef _Atomic int ai_t;

extern int __user * const gup;
typedef typeof(gup) uptr_t;
typedef typeof_unqual(uptr_t *) uptrp_t;
typedef int __user * const uptr_t;

void t_top_unqual(void)
{
	ci_u_t mut = 0;

	mut = 1;
	(void)mut;
}

void t_const_ptr(cip_t p)
{
	*p = 1;
}

void t_const_ptr_ptr(cipp_t pp)
{
	**pp = 1;
}

void t_discard_const(cip_t p, int *plain)
{
	plain = p;
	(void)plain;
}

void t_discard_atomic(aip_t ap, int *plain)
{
	plain = ap;
	(void)plain;
}

void t_const_uptr_as(uptrp_t up, int *plain)
{
	*up = plain;
}

void t_const_uptr_assign(uptrp_t up, int __user *u)
{
	*up = u;
}

/*
 * check-name: typeof-unqual-ptr-typedef-redecl
 * check-command: sparse -Waddress-space -std=c23 -Wno-decl $file
 *
 * check-error-start
typeof-unqual-ptr-typedef-redecl.c:36:9: error: assignment to const expression
typeof-unqual-ptr-typedef-redecl.c:41:9: error: assignment to const expression
typeof-unqual-ptr-typedef-redecl.c:46:15: warning: incorrect type in assignment (different modifiers)
typeof-unqual-ptr-typedef-redecl.c:46:15:    expected int *plain
typeof-unqual-ptr-typedef-redecl.c:46:15:    got int const [usertype] *[usertype] p
typeof-unqual-ptr-typedef-redecl.c:52:15: warning: incorrect type in assignment (different modifiers)
typeof-unqual-ptr-typedef-redecl.c:52:15:    expected int *plain
typeof-unqual-ptr-typedef-redecl.c:52:15:    got int [atomic] [usertype] *[usertype] ap
typeof-unqual-ptr-typedef-redecl.c:58:13: warning: incorrect type in assignment (different address spaces)
typeof-unqual-ptr-typedef-redecl.c:58:13:    expected int [noderef] __user *const [usertype]
typeof-unqual-ptr-typedef-redecl.c:58:13:    got int *plain
typeof-unqual-ptr-typedef-redecl.c:63:9: error: assignment to const expression
 * check-error-end
 */
