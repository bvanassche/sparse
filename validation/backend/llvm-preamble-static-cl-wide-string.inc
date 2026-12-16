struct S {
	const __WCHAR_TYPE__ *p;
};

static inline const struct S *get_ws(void)
{
	return &(static const struct S){ L"ab" };
}

const struct S *pre_ws(void)
{
	return get_ws();
}
