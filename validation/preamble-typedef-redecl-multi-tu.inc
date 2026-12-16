enum E : unsigned char;

typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(enum E, aligned),
	(long)0, (int)0)) td_a;

typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(enum E, aligned),
	(long)0, (int)0)) td_b;
