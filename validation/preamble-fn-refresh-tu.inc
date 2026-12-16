struct sf_e3;
extern typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf_e3, designated_init),
	(long)0, (int)0)) fn_self(int);
extern void fn_comp(typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf_e3, designated_init),
	(long)0, (int)0)));
