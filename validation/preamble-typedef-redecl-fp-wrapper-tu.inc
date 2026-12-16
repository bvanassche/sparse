struct S;
typedef typeof(__builtin_choose_expr(__builtin_has_attribute(struct S, aligned),
				     (long *)0, (int *)0)) arg_t;
typedef void fn_t(arg_t);
typedef void fn_t();
typedef fn_t *fp_t;
typedef fn_t *fp_t;
