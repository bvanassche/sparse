typedef unsigned int u32;
typedef unsigned long long u64;

extern void sink32(u32 x);

static inline void split64(u64 val)
{
	sink32((u32)val);
	sink32((u32)(val >> 32));
}

static inline void split64_parens(u64 val)
{
	sink32((u32)(val));
}

static inline void outer_split64(u64 val)
{
	split64(val);
}

static inline u32 implicit_narrow(u64 val)
{
	return val;
}

static inline void inner_const(void)
{
	u32 x = (u32)0x1000000ffULL;
	(void)x;
}

void test_inline_casts(void)
{
	split64(0x8000000000000000ULL);
	split64(0x1000000ffULL);
	split64_parens(0x1000000ffULL);
	outer_split64(0x1000000ffULL);

	/* Caller-side, local constant, and implicit narrowing still warn. */
	split64((u32)0x1000000ffULL);
	sink32(implicit_narrow(0x1000000ffULL));
	inner_const();
	sink32((u32)0x1000000ffULL);
}

/*
 * check-name: inline-cast-truncate
 * check-command: sparse -Wno-decl -Wcast-truncate $file
 *
 * check-error-start
inline-cast-truncate.c:41:22: warning: cast truncates bits from constant value (1000000ff becomes ff)
inline-cast-truncate.c:24:16: warning: cast truncates bits from constant value (1000000ff becomes ff)
inline-cast-truncate.c:29:22: warning: cast truncates bits from constant value (1000000ff becomes ff)
inline-cast-truncate.c:44:21: warning: cast truncates bits from constant value (1000000ff becomes ff)
 * check-error-end
 */
