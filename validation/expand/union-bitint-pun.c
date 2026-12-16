constexpr union U70 {
	signed _BitInt(70) s;
	unsigned _BitInt(70) u;
} u_s_neg = { .s = -1wb },
  u_u_msb = { .u = (unsigned _BitInt(70))1wb << 69 };

_Static_assert(((unsigned _BitInt(71))u_s_neg.u >> 64) == 63wb, "u70 zero-ext");
_Static_assert(((__int128)u_u_msb.s) < 0, "u70 sign-ext");
_Static_assert((((unsigned _BitInt(72))u_u_msb.s) >> 64) == 224wb, "u72 trunc");

unsigned long long rt_u70_to_u71_hi(void)
{
	return (unsigned long long)(((unsigned _BitInt(71))u_s_neg.u) >> 64);
}

int rt_compound_u70_s_neg(void)
{
	return ((union U70){ .s = -1wb }).u == ~(unsigned _BitInt(70))0wb;
}

int rt_compound_u70_u_msb(void)
{
	return ((union U70){ .u = (unsigned _BitInt(70))1wb << 69 }).s < 0wb;
}

int rt_u128_and_u37_pun(void)
{
	static const union U128 {
		__int128 s;
		unsigned __int128 u;
	} u128 = { .s = -1 };
	union U37 {
		signed _BitInt(37) s;
		unsigned _BitInt(37) u;
	};
	return (unsigned _BitInt(128))u128.u == ~(unsigned _BitInt(128))0wb &&
	       ((union U37){ .s = -1wb }).u == ~(unsigned _BitInt(37))0wb;
}

/*
 * check-name: union-bitint-pun
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\.64 *\$63$
 * check-output-pattern(3): ret\.32 *\$1$
 * check-output-excludes: ret\.32 *\$0$
 */
