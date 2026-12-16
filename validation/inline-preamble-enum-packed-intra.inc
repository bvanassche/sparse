enum E15 : int;

static inline int get_packed15(void)
{
	return __builtin_has_attribute(enum E15, packed);
}

static inline int use_packed15(void)
{
	return get_packed15();
}
