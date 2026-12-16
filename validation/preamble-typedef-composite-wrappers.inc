struct S;

typedef typeof(__builtin_choose_expr(__builtin_has_attribute(struct S, aligned),
				     0L, 0)) ret_t;
typedef typeof(__builtin_choose_expr(__builtin_has_attribute(struct S, aligned),
				     (long *)0, (int *)0)) arg_t;

typedef ret_t (*outer_fn_t)(void (*)(arg_t));
typedef ret_t (*outer_fn_t)(void (*)());
