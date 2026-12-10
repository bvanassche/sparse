/*
 * A constant __builtin_object_size() type argument that contains a
 * negative-to-unsigned cast wider than 64 bits must be folded when
 * deciding whether the pointer argument is unevaluated, so that the
 * layout of struct box is not frozen before enum e is completed.
 */
__SIZE_TYPE__ bos_wide_expr(void)
{
	enum e : unsigned char;
	struct box { char pad; enum e e; };
	auto r = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }),
		(((unsigned _BitInt(128))-1 == ~(unsigned _BitInt(128))0) - 1));
	_Static_assert(sizeof(r) > 0, "r");
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box) == 16 && sizeof(struct box) == 32,
		       "wide_expr");
	return r;
}

__SIZE_TYPE__ bos_wide_constexpr(void)
{
	enum e : unsigned char;
	struct box { char pad; enum e e; };
	constexpr unsigned _BitInt(128) c = (unsigned _BitInt(128))-1;
	auto r = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }),
		(int)(c == ~(unsigned _BitInt(128))0) - 1);
	_Static_assert(sizeof(r) > 0, "r");
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box) == 16 && sizeof(struct box) == 32,
		       "wide_constexpr");
	return r;
}

/*
 * check-name: expand-bitint-bos-uneval
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.64 *\\$32$
 * check-output-excludes: ret\\.64 *\\$2$
 */
