/*
 * When an earlier TU defines a preamble-declared inline function non-inline
 * and a later TU provides an inline definition whose address is taken via a
 * preamble helper, sparse must still evaluate the later TU's inline definition
 * and linearize inline helpers it accesses. Block-scope extern redeclarations
 * of an incomplete struct in the preamble or an earlier TU must also not cache
 * an incomplete size once the struct is completed.
 */
struct sb {
	int a;
	long b;
};

_Static_assert(sizeof(vb) == sizeof(struct sb), "block extern sizeof");
_Static_assert(_Alignof(vb) == _Alignof(struct sb), "block extern alignof");

static inline int helper(void)
{
	int *p = 1;
	return (int)(long)p;
}

inline int f(void)
{
	int *q = 1;
	int (*fp)(void) = helper;
	return (int)(long)q + fp();
}

int (*(*use_f(void))(void))(void)
{
	return get_f;
}

/*
 * check-name: extern-redecl-include-inline-order-eval
 * check-command: test-linearize -m64 -std=gnu99 -Wno-decl -include ./extern-redecl-include-inline-order-eval.inc ./extern-redecl-include-inline-order-eval-tu1.inc $file
 *
 * check-output-start
f:
.L0:
	<entry-point>
	ret.32      $1


blk_tu1:
.L2:
	<entry-point>
	ret


use_f:
.L4:
	<entry-point>
	ret.64      get_f


get_f:
.L6:
	<entry-point>
	ret.64      f


f:
.L8:
	<entry-point>
	call.32     %r9 <- helper
	add.32      %r10 <- %r9, $1
	ret.32      %r10


helper:
.L10:
	<entry-point>
	ret.32      $1


 * check-output-end
 *
 * check-error-start
extern-redecl-include-inline-order-eval.c:25:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-inline-order-eval.c:25:18:    expected int *q
extern-redecl-include-inline-order-eval.c:25:18:    got int
extern-redecl-include-inline-order-eval.c:19:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-inline-order-eval.c:19:18:    expected int *p
extern-redecl-include-inline-order-eval.c:19:18:    got int
 * check-error-end
 */
