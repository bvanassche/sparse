/*
 * When a -include preamble inline declaration already has sym->evaluated == 1
 * (from preamble deferred duplicate checks or an earlier TU), taking its
 * address in a translation unit that defines it must still evaluate the
 * current TU's definition and any inline helpers it accesses.
 */
#define __user __attribute__((noderef, address_space(__user)))

int (*use_f(void))(void)
{
	return f;
}

extern inline int f(void)
{
	int __user *p = (int __user *)0;
	int *q = p;
	int (*ip)(void) = inner;
	return *q + ip();
}

static inline int helper(void)
{
	int *p = 1;
	return (int)(long)p;
}

inline int g(void)
{
	int *q = 1;
	int (*fp)(void) = helper;
	return (int)(long)q + fp();
}

int (*(*use_g(void))(void))(void)
{
	return get_g;
}

/*
 * check-name: extern-redecl-include-inline-eval
 * check-command: test-linearize -m64 -std=gnu99 -Wno-decl -include ./extern-redecl-include-inline-eval.inc ./extern-redecl-include-inline-eval-tu1.inc $file
 *
 * check-output-start
use_f:
.L0:
	<entry-point>
	ret.64      f


use_g:
.L2:
	<entry-point>
	ret.64      get_g


f:
.L4:
	<entry-point>
	load.32     %r6 <- 0[$0]
	call.32     %r8 <- inner
	add.32      %r9 <- %r6, %r8
	ret.32      %r9


get_g:
.L6:
	<entry-point>
	ret.64      g


inner:
.L8:
	<entry-point>
	ret.32      $0


g:
.L10:
	<entry-point>
	call.32     %r16 <- helper
	add.32      %r17 <- %r16, $1
	ret.32      %r17


helper:
.L12:
	<entry-point>
	ret.32      $1


 * check-output-end
 *
 * check-error-start
extern-redecl-include-inline-eval.c:17:18: warning: incorrect type in initializer (different address spaces)
extern-redecl-include-inline-eval.c:17:18:    expected int *q
extern-redecl-include-inline-eval.c:17:18:    got int [noderef] __user *p
extern-redecl-include-inline-eval.c: note: in included file (through builtin):
./extern-redecl-include-inline-eval.inc:6:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-inline-eval.inc:6:18:    expected int y
./extern-redecl-include-inline-eval.inc:6:18:    got void *
extern-redecl-include-inline-eval.c:30:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-inline-eval.c:30:18:    expected int *q
extern-redecl-include-inline-eval.c:30:18:    got int
extern-redecl-include-inline-eval.c:24:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-inline-eval.c:24:18:    expected int *p
extern-redecl-include-inline-eval.c:24:18:    got int
 * check-error-end
 */
