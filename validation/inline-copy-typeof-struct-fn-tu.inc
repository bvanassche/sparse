extern inline int h_struct(void);
extern inline int h_fn(void);

static inline int outer_struct_fn_typeof(void)
{
	struct ls {
		typeof(&h_struct) fp;
	};
	enum { K1 = sizeof(struct ls) };
	typedef typeof(&h_fn) fn_ret_t(struct ls *);
	enum { K2 = __builtin_types_compatible_p(fn_ret_t, fn_ret_t) };
	struct ls s = { 0 };
	return (int)sizeof(s) +
	       __builtin_types_compatible_p(fn_ret_t, fn_ret_t) + K1 + K2;
}
