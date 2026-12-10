enum e_pre_stmt : unsigned char;
struct box_pre_stmt { char pad; enum e_pre_stmt e; };

static inline int unused_pre_stmt_auto(void)
{
	return (int)sizeof(({
		auto x = (struct box_pre_stmt){ .pad = 1 };
		enum { N = sizeof(x) };
		N;
	}));
}

enum e_pre_ce : unsigned char;
struct box_pre_ce { char pad; enum e_pre_ce e; };

static inline int unused_pre_stmt_ce(void)
{
	return (int)sizeof(({
		constexpr struct box_pre_ce x = { .pad = 1 };
		typeof(int[x.pad]) arr;
		(int)sizeof(arr);
	}));
}
