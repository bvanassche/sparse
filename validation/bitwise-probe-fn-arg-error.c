#define __bitwise __attribute__((bitwise))

typedef unsigned int __bitwise bw_a;
typedef unsigned int __bitwise bw_b;

struct D3 {
	int bad : 65;
	int x;
};
struct C3 {
	struct D3 *d;
};
struct B3 {
	struct C3 *c;
};
struct A3 {
	struct B3 *b;
};

struct HoldFnArg {
	int bad_arg : 65;
	int y;
};
struct HoldFn {
	int (*fn)(struct HoldFnArg);
};
struct WrapFn {
	struct HoldFn *h;
};

struct StmtArg {
	int bad_stmt : 65;
	int z;
};
struct StmtHolder {
	int (*stmt_fn)(struct StmtArg);
};
struct WrapStmt {
	struct StmtHolder *sh;
};

struct ProbeOnlyArg {
	int bad_probe : 65;
	bw_a a;
};
struct HoldProbeOnlyFn {
	int (*fn)(struct ProbeOnlyArg);
};
struct WrapProbeOnlyFn {
	struct HoldProbeOnlyFn *h;
};

struct BadBwArg {
	bw_a a;
};
static inline int take_bw_fn(int (*fn)(struct BadBwArg))
{
	(void)fn;
	return 0;
}
struct HoldBwFn {
	int (*fn)(struct BadBwArg);
};
struct WrapBwFn {
	struct HoldBwFn *h;
};

_Static_assert(sizeof(struct A3) > 0, "A3");
_Static_assert(sizeof(struct WrapFn) > 0, "WrapFn");
_Static_assert(sizeof(struct WrapStmt) > 0, "WrapStmt");
_Static_assert(sizeof(struct WrapProbeOnlyFn) > 0, "WrapProbeOnlyFn");
_Static_assert(sizeof(struct WrapBwFn) > 0, "WrapBwFn");

int probe_multihop_and_fnarg(int x)
{
	struct A3 *a = (void *)0;
	struct WrapFn *w = (void *)0;
	struct WrapProbeOnlyFn *wp = (void *)0;
	struct WrapBwFn *wb = (void *)0;
	char buf[8];
	int r1 = __builtin_object_size((a->b->c->d->x && x) ? buf : buf + 1, 0);
	int r2 = __builtin_object_size((w->h->fn && x) ? buf : buf + 1, 0);
	int r3 = __builtin_object_size((wp->h->fn && x) ? buf : buf + 1, 0);
	int r4 = __builtin_object_size((wb->h->fn && x) ? buf : buf + 1, 0);
	int r5 = __builtin_object_size((({ struct WrapStmt *ws = (void *)0; ws->sh->stmt_fn; }) && x) ? buf : buf + 1, 0);

	if (0)
		return take_bw_fn(wb->h->fn);
	return r1 + r2 + r3 + r4 + r5;
}

struct D3 live_d3;
struct HoldFnArg live_arg;
struct StmtArg live_stmt_arg;

/*
 * check-name: bitwise-probe-fn-arg-error
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-probe-fn-arg-error.c:7:17: error: bitfield 'bad' is wider (65) than its type (int)
bitwise-probe-fn-arg-error.c:21:21: error: bitfield 'bad_arg' is wider (65) than its type (int)
bitwise-probe-fn-arg-error.c:32:22: error: bitfield 'bad_stmt' is wider (65) than its type (int)
 * check-error-end
 */
