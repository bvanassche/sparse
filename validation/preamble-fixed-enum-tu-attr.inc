enum E7a : unsigned int;
typedef typeof(__builtin_choose_expr(
	_Alignof(enum E7a) >= 16,
	(unsigned short)0, 0ULL)) raw7a_t;

static inline int f7a(void)
{
	return _Alignof(enum E7a);
}

enum E7b : unsigned int;

static inline int f7b(void)
{
	enum E7b x = (enum E7b)1;

	return (int)x;
}
