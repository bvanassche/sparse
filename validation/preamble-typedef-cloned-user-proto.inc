struct S;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct S, aligned),
	(long)0, (int)0)) ret_t;
typedef ret_t fn_t();
