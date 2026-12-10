/*
 * Self-referential, mutual, pointer-wrapped, and bitwise deferred typeof
 * cycles must terminate with errors instead of looping infinitely or
 * overflowing the stack, while valid self-referential struct pointer typeofs
 * remain accepted.
 */
struct ValidNode {
	typeof(typeof((struct ValidNode *)0)) next;
	int val;
};
struct ValidNode g_valid;

struct BadBwArith {
	typeof(((struct BadBwArith *)0)->b + 1) __attribute__((bitwise)) b;
};
struct BadBwArith g_bwa;

struct BadBwCmp {
	typeof(typeof(((struct BadBwCmp *)0)->b == 0)) __attribute__((bitwise)) b;
};
struct BadBwCmp g_bwc;

struct BadDirect {
	typeof(typeof(((struct BadDirect *)0)->a)) a;
};
int use_direct(struct BadDirect *p)
{
	return (int)p->a;
}

struct BadMutual {
	typeof(typeof(((struct BadMutual *)0)->b)) a;
	typeof(typeof(((struct BadMutual *)0)->a)) b;
};
int use_mutual(struct BadMutual *p)
{
	return (int)p->a;
}

struct BadPtr {
	typeof(typeof(((struct BadPtr *)0)->a)) *a;
};
void *use_ptr(struct BadPtr *p)
{
	return p->a;
}

struct BadAddr {
	typeof(typeof(&((struct BadAddr *)0)->a)) a;
};
int use_addr(struct BadAddr *p)
{
	return p->a != 0;
}

/* Deep (>64-level) valid pointer typedef chain must not false-error */
typedef int ********deep_p8;
typedef deep_p8 ********deep_p16;
typedef deep_p16 ********deep_p24;
typedef deep_p24 ********deep_p32;
typedef deep_p32 ********deep_p40;
typedef deep_p40 ********deep_p48;
typedef deep_p48 ********deep_p56;
typedef deep_p56 ********deep_p64;
typedef deep_p64 **deep_p66;
static deep_p66 g_deep_x;
static int g_deep_sz = sizeof(deep_p66);
static typeof(g_deep_x) g_deep_y;

/*
 * check-name: typeof-nested-cycle
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-nested-cycle.c:14:40: warning: restricted unknown type 10 degrades to integer
typeof-nested-cycle.c:24:22: error: recursive typeof
typeof-nested-cycle.c:33:22: error: recursive typeof
typeof-nested-cycle.c:41:22: error: recursive typeof
typeof-nested-cycle.c:49:22: error: recursive typeof
typeof-nested-cycle.c:53:21: error: incompatible types for operation (!=):
typeof-nested-cycle.c:53:21:    bad type a
typeof-nested-cycle.c:53:21:    int
 * check-error-end
 */
