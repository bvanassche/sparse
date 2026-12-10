/*
 * A context-dependent expression in a function parameter type (including K&R
 * parameters of GNU nested functions) makes the parameter and function
 * context-dependent so deferred duplicate checks do not evaluate them with
 * current_fn == NULL.
 */
static inline int outer_proto(int n, ...)
{
	int inner(typeof(({ __builtin_va_list ap; __builtin_va_start(ap, n);
			    __builtin_va_end(ap); 0; })) p, ...)
	{
		extern typeof(p) b_param_x;
		extern typeof(p) b_param_x;

		return b_param_x + p;
	}
	int inner_chain(typeof(({ __builtin_va_list ap; __builtin_va_start(ap, n);
				  __builtin_va_end(ap); 0; })) p,
			typeof(p) q, ...)
	{
		extern typeof(q) b_param_q;
		extern typeof(q) b_param_q;

		return b_param_q + q;
	}

	return inner(0) + inner_chain(0, 0);
}

int call_outer_proto(void)
{
	return outer_proto(1, 2);
}

static inline int outer_kr(int n, ...)
{
	__builtin_va_list ap;
	typedef typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) ctx_t;

	int inner_kr(p)
		typeof((__builtin_va_start(ap, n), 0)) p;
	{
		extern typeof(p) b_kr_p;
		extern typeof(p) b_kr_p;

		return b_kr_p + p;
	}
	int inner_kr_td(p)
		ctx_t p;
	{
		extern typeof(p) b_kr_td;
		extern typeof(p) b_kr_td;

		return b_kr_td + p;
	}
	extern typeof(inner_kr) b_kr_fn;
	extern typeof(inner_kr) b_kr_fn;

	(void)b_kr_fn;
	return inner_kr(0) + inner_kr_td(0);
}

/*
 * check-name: extern-redecl-param-ctx
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 */
