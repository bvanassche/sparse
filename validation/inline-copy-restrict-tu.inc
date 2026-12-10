struct s_restrict_in;
enum e_restrict_in : unsigned char;
struct box_restrict_in { char pad; enum e_restrict_in e; };

static inline int inl_restrict_std(void)
{
	typedef typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct s_restrict_in, packed), 0LL, 0))
		__attribute__((bitwise)) bw_std_t;
	bw_std_t a = (__attribute__((force)) bw_std_t)0;
	bw_std_t b = a;
	return (int)sizeof(b);
}

static inline int inl_restrict_tag(void)
{
	typedef typeof(__builtin_choose_expr(
		sizeof(struct box_restrict_in) == 32, 0LL, 0))
		__attribute__((bitwise)) bw_tag_t;
	return (int)sizeof(bw_tag_t);
}
