struct sf;

static inline int test_auto_nested_static(void)
{
	struct local_s {
		typeof(__builtin_choose_expr(
			__builtin_has_attribute(struct sf, packed),
			(long long)0, (short)0)) f;
	};
	struct W { const struct local_s *p; };
	auto arr = (struct W[]){ { .p = &(static struct local_s){ 7 } } };
	_Static_assert(sizeof(arr) > 0, "arr");
	const struct local_s *q = arr[0].p;
	return sizeof(q->f) + q->f;
}

static inline int test_autotype_nested_static(void)
{
	struct local_s {
		typeof(__builtin_choose_expr(
			__builtin_has_attribute(struct sf, packed),
			(long long)0, (short)0)) f;
	};
	struct W { const struct local_s *p; };
	__auto_type arr = (struct W[]){ { .p = &(static struct local_s){ 7 } } };
	_Static_assert(sizeof(arr) > 0, "arr");
	const struct local_s *q = arr[0].p;
	return sizeof(q->f) + q->f;
}
