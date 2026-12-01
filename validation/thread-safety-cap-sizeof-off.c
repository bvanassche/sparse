/* C3: examine_symbol_type on capability-returning call when -Wthread-safety is OFF */
struct __attribute__((capability("mutex"))) Big;
typedef struct Big BigCap;
BigCap get_big(void);
_Static_assert(_Generic(get_big, BigCap (*)(void): 1, default: 0), "ok");

struct Big {
	int a, b, c, d;
};

int test_sizeof_cap_call(void)
{
	_Static_assert(sizeof(get_big()) == sizeof(struct Big), "size match");
	return sizeof(get_big());
}

/* Incomplete symbol referenced by acquired_before on a non-capability decl */
struct Incomplete;
extern struct Incomplete inc_sym;
int non_cap_ab __attribute__((acquired_before(inc_sym)));
struct Incomplete { int a; int b; };
_Static_assert(sizeof(inc_sym) == 2 * sizeof(int), "incomplete size match");

/* Incomplete symbols reached through typeof while checking an attribute */
struct __attribute__((capability("mutex"))) TofBig;
extern struct TofBig tof_g;
extern struct TofBig tof_m;
extern typeof(tof_g) tof_h __attribute__((guarded_by(tof_m)));
extern typeof(tof_h) tof_k __attribute__((guarded_by(tof_m)));
extern int tof_x __attribute__((guarded_by(tof_k)));
struct TofBig { int a, b, c, d; };
_Static_assert(sizeof(tof_g) == sizeof(struct TofBig), "typeof operand");
_Static_assert(sizeof(tof_h) == sizeof(struct TofBig), "typeof");
_Static_assert(sizeof(tof_k) == sizeof(struct TofBig), "typeof of typeof");

/* ... through a statement expression and through a folded comparison */
typedef typeof((void *)0) tof_null_t;
extern struct TofInc1 tof_inc1;
extern struct TofInc2 tof_inc2;
int tof_a __attribute__((guarded_by(({ (void)&tof_inc1; tof_m; }))));
int tof_b __attribute__((guarded_by(((void *)0 == (tof_null_t)((void)&tof_inc2, (void *)0) ? tof_m : tof_m))));
struct TofInc1 { int v[3]; };
struct TofInc2 { int v[5]; };
_Static_assert(sizeof(tof_inc1) == 3 * sizeof(int), "statement expression");
_Static_assert(sizeof(tof_inc2) == 5 * sizeof(int), "folded comparison");

/*
 * check-name: thread-safety capability call sizeof with -Wthread-safety off
 * check-command: sparse -Wno-decl $file
 */
