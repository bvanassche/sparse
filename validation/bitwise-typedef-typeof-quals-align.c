/*
 * Redeclaring a typeof() typedef must preserve const, volatile, _Atomic,
 * address_space/noderef, and aligned(N) on both earlier and later users
 * (including pointers, arrays, nested typedef chains, and typeof_unqual).
 */
#define __user __attribute__((noderef, address_space(__user)))

extern const int g_c;
extern volatile int g_v;
extern _Atomic int g_a;
typedef struct { char b[64]; } __attribute__((aligned(64))) al64;
extern al64 g_al;

typedef typeof(g_v) td_v_before;
void f_v_before(td_v_before *vp) { int *p = vp; (void)p; }
typedef typeof(g_v) td_v_before;

typedef typeof(int __user) td_u_before;
void f_u_before(td_u_before *up) { int *p = up; (void)*up; (void)p; }
typedef typeof(int __user) td_u_before;

typedef typeof(g_al) td_al_before;
int f_al_before(void) { return _Alignof(td_al_before); }
typedef typeof(g_al) td_al_before;

typedef typeof(g_c) td_c;
typedef typeof(g_c) td_c;
typedef typeof(g_v) td_v;
typedef typeof(g_v) td_v;
typedef typeof(g_a) td_a;
typedef typeof(g_a) td_a;
typedef typeof(int __user) td_u;
typedef typeof(int __user) td_u;
typedef typeof(g_al) td_al;
typedef typeof(g_al) td_al;

typedef td_c td_c2;
typedef td_u td_u2;
typedef td_al td_al2;

void f_unqual(void)
{
	typeof_unqual(td_c) x = 0;

	x = 1;
	(void)x;
}

void f_v(td_v *vp) { int *p = vp; (void)p; }
void f_a(td_a *ap) { int *p = ap; (void)p; }
void f_u(td_u *up) { int *p = up; (void)*up; (void)p; }
void f_u2(td_u2 *up) { int *p = up; (void)*up; (void)p; }

void f_al(void)
{
	_Static_assert(_Alignof(td_al) == 64, "al");
	_Static_assert(_Alignof(td_al2) == 64, "al2");
	_Static_assert(_Alignof(td_al_before) == 64, "al_before");
	_Static_assert(_Alignof(td_al[2]) == 64, "al arr");
	_Static_assert(_Alignof(td_al *) == _Alignof(void *), "al ptr");
}

void f_c(void) { td_c x = 0; x = 1; }
void f_c2(void) { td_c2 x = 0; x = 1; }

/*
 * check-name: bitwise-typedef-typeof-quals-align
 * check-command: sparse -std=gnu23 -Waddress-space -Wno-decl $file
 *
 * check-error-start
bitwise-typedef-typeof-quals-align.c:15:45: warning: incorrect type in initializer (different modifiers)
bitwise-typedef-typeof-quals-align.c:15:45:    expected int *p
bitwise-typedef-typeof-quals-align.c:15:45:    got int volatile [usertype] *vp
bitwise-typedef-typeof-quals-align.c:19:45: warning: incorrect type in initializer (different address spaces)
bitwise-typedef-typeof-quals-align.c:19:45:    expected int *p
bitwise-typedef-typeof-quals-align.c:19:45:    got int [noderef] [usertype] __user *[signed] up
bitwise-typedef-typeof-quals-align.c:49:31: warning: incorrect type in initializer (different modifiers)
bitwise-typedef-typeof-quals-align.c:49:31:    expected int *p
bitwise-typedef-typeof-quals-align.c:49:31:    got int volatile [usertype] *vp
bitwise-typedef-typeof-quals-align.c:50:31: warning: incorrect type in initializer (different modifiers)
bitwise-typedef-typeof-quals-align.c:50:31:    expected int *p
bitwise-typedef-typeof-quals-align.c:50:31:    got int [atomic] [usertype] *ap
bitwise-typedef-typeof-quals-align.c:51:31: warning: incorrect type in initializer (different address spaces)
bitwise-typedef-typeof-quals-align.c:51:31:    expected int *p
bitwise-typedef-typeof-quals-align.c:51:31:    got int [noderef] [usertype] __user *[signed] up
bitwise-typedef-typeof-quals-align.c:52:33: warning: incorrect type in initializer (different address spaces)
bitwise-typedef-typeof-quals-align.c:52:33:    expected int *p
bitwise-typedef-typeof-quals-align.c:52:33:    got int [noderef] [usertype] __user *[signed] up
bitwise-typedef-typeof-quals-align.c:63:30: error: assignment to const expression
bitwise-typedef-typeof-quals-align.c:64:32: error: assignment to const expression
bitwise-typedef-typeof-quals-align.c:19:56: warning: dereference of noderef expression
bitwise-typedef-typeof-quals-align.c:51:42: warning: dereference of noderef expression
bitwise-typedef-typeof-quals-align.c:52:44: warning: dereference of noderef expression
 * check-error-end
 */
