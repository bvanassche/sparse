typedef int fn_t();
typedef typeof(fn_t) alias1_t;
typedef typeof(fn_t) *ptr_t;
typedef typeof(alias1_t) alias2_t;
typedef alias1_t *outer_t;
typedef alias1_t *arr_t[2];
typedef alias1_t *ret_t(void);
typedef void cb_t(alias1_t *);

enum {
	K1 = __builtin_types_compatible_p(alias1_t, int ()),
	K2 = __builtin_types_compatible_p(ptr_t, int (*)()),
	K3 = __builtin_types_compatible_p(alias2_t, int ()),
	K4 = __builtin_types_compatible_p(outer_t, int (*)()),
	K5 = __builtin_types_compatible_p(arr_t, int (*[2])()),
	K6 = __builtin_types_compatible_p(ret_t, int *()),
	K7 = __builtin_types_compatible_p(cb_t, void (int (*)())),
};

typedef int fn_t(int);

void t_fn(fn_t *p)
{
	p();
	p("hi");
}

void t_al(alias1_t *p)
{
	p();
	p("hi");
}

void t_ptr(ptr_t p)
{
	p();
	p("hi");
}

void t_al2(alias2_t *p)
{
	p();
	p("hi");
}

void t_outer(outer_t p)
{
	p();
	p("hi");
}

void t_arr(arr_t a)
{
	a[0]();
	a[0]("hi");
}

void t_ret(ret_t *r)
{
	r()();
	r()("hi");
}

void t_cb(cb_t *cb, int (*bad)(int, int))
{
	cb(bad);
}

/*
 * check-name: typedef-typeof-fn-proto-propagate
 * check-command: sparse -m64 -std=gnu11 -Wno-decl $file
 *
 * check-error-start
typedef-typeof-fn-proto-propagate.c:24:10: error: not enough arguments for function p
typedef-typeof-fn-proto-propagate.c:30:10: error: not enough arguments for function p
typedef-typeof-fn-proto-propagate.c:36:10: error: not enough arguments for function p
typedef-typeof-fn-proto-propagate.c:42:10: error: not enough arguments for function p
typedef-typeof-fn-proto-propagate.c:48:10: error: not enough arguments for function p
typedef-typeof-fn-proto-propagate.c:54:13: error: not enough arguments for function <noident>
typedef-typeof-fn-proto-propagate.c:60:12: error: not enough arguments for function <noident>
typedef-typeof-fn-proto-propagate.c:66:12: warning: incorrect type in argument 1 (different argument counts)
typedef-typeof-fn-proto-propagate.c:66:12:    expected int ( [usertype] * )( ... )
typedef-typeof-fn-proto-propagate.c:66:12:    got int ( *bad )( ... )
typedef-typeof-fn-proto-propagate.c:25:11: warning: non size-preserving pointer to integer cast
typedef-typeof-fn-proto-propagate.c:31:11: warning: non size-preserving pointer to integer cast
typedef-typeof-fn-proto-propagate.c:37:11: warning: non size-preserving pointer to integer cast
typedef-typeof-fn-proto-propagate.c:43:11: warning: non size-preserving pointer to integer cast
typedef-typeof-fn-proto-propagate.c:49:11: warning: non size-preserving pointer to integer cast
typedef-typeof-fn-proto-propagate.c:55:14: warning: non size-preserving pointer to integer cast
typedef-typeof-fn-proto-propagate.c:61:13: warning: non size-preserving pointer to integer cast
 * check-error-end
 */
