int proto_fn1(int);
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct S, packed),
	proto_fn1, proto_fn1)) f_t;
