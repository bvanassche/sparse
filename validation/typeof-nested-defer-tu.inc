static inline int h_unused(void)
{
	int *p = 1;
	return 0;
}

static inline int outer_unused(void)
{
	return (int)sizeof(typeof(typeof(&h_unused)));
}

static inline int h_used(void)
{
	int *p = 1;
	return 0;
}

extern typeof(typeof(&h_used)) g_used;

static inline int outer_unused_array(void)
{
	return (int)sizeof(typeof(char[sizeof(typeof(&h_unused))]));
}

struct S_cl_def {
	int (*fp)(void);
};
struct S_arr_def {
	int arr[4];
};

static inline int outer_unused_extra(void)
{
	return (int)sizeof(typeof(typeof((struct S_cl_def){ .fp = &h_unused }))) +
	       (int)sizeof(typeof(char[({ typeof(&h_unused) q = 0; (void)q; 1; })])) +
	       (int)sizeof(typeof(char[sizeof(&h_unused)])) +
	       (int)sizeof(typeof(typeof(__builtin_offsetof(struct S_arr_def, arr[sizeof(typeof(&h_unused)) - sizeof(typeof(&h_unused))]))));
}

static inline int h_used_cl(void)
{
	int *p = 1;
	return 0;
}

extern typeof(typeof((struct S_cl_def){ .fp = &h_used_cl })) g_used_cl;

struct T_deref_def {
	typeof(&h_unused) m;
};
struct T_outer_def {
	struct T_deref_def *sub_ptr;
	struct T_deref_def *arr[2];
};
extern struct T_deref_def *gp_deref_def;
extern struct T_deref_def *gp_deref_def2;
extern struct T_outer_def *gp_outer_def;
extern struct T_outer_def g_outer_def;
extern struct T_deref_def *fn_ret_deref_ptr(void);

static inline int outer_unused_deref_btc(void)
{
	return (int)sizeof(typeof(char[1 + __builtin_types_compatible_p(typeof(&h_unused), int *)])) +
	       (int)sizeof(typeof(typeof(*gp_deref_def))) +
	       (int)sizeof(typeof(typeof(gp_deref_def->m))) +
	       (int)sizeof(typeof(typeof(gp_deref_def[0]))) +
	       (int)sizeof(typeof(typeof(*(struct { typeof(&h_unused) m; } *)0))) +
	       (int)sizeof(typeof(typeof(gp_outer_def->sub_ptr->m))) +
	       (int)sizeof(typeof(typeof(gp_outer_def->arr[0]->m))) +
	       (int)sizeof(typeof(typeof(g_outer_def.sub_ptr->m))) +
	       (int)sizeof(typeof(typeof(((struct T_outer_def *)0)->sub_ptr->m))) +
	       (int)sizeof(typeof(typeof(gp_outer_def->sub_ptr[0]))) +
	       (int)sizeof(typeof(typeof((*gp_outer_def->sub_ptr).m))) +
	       (int)sizeof(typeof(typeof(fn_ret_deref_ptr()->m))) +
	       (int)sizeof(typeof(typeof(*fn_ret_deref_ptr()))) +
	       (int)sizeof(typeof(typeof(_Generic(0, int: gp_deref_def)->m))) +
	       (int)sizeof(typeof(typeof((__builtin_choose_expr(1, gp_deref_def, gp_deref_def2))->m)));
}
