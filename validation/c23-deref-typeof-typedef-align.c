typedef long long __attribute__((aligned(4))) a4;
typedef long long __attribute__((aligned(16))) a16;

a4 x4;
const a4 cx4;
a16 x16;
typeof(x4) *p_tx4;
typeof_unqual(cx4) *p_tux4;
typeof(x16) *p_tx16;
typedef typeof(x4) td_tx4;
td_tx4 *p_td4;
typeof(typeof(x4)) *p_ttx4;

void test(void)
{
	auto d4 = *p_tx4;
	auto du4 = *p_tux4;
	auto d16 = *p_tx16;
	auto td4 = *p_td4;
	auto tt4 = *p_ttx4;

	static_assert(_Alignof(*p_tx4) == 4, "*p_tx4");
	static_assert(_Alignof(typeof(*p_tx4)) == 4, "typeof(*p_tx4)");
	static_assert(_Alignof(d4) == 4, "auto d4");
	static_assert(_Alignof(*p_tux4) == 4, "*p_tux4");
	static_assert(_Alignof(du4) == 4, "auto du4");
	static_assert(_Alignof(*p_tx16) == 16, "*p_tx16");
	static_assert(_Alignof(typeof(*p_tx16)) == 16, "typeof(*p_tx16)");
	static_assert(_Alignof(d16) == 16, "auto d16");
	static_assert(_Alignof(*p_td4) == 4, "*p_td4");
	static_assert(_Alignof(td4) == 4, "auto td4");
	static_assert(_Alignof(*p_ttx4) == 4, "*p_ttx4");
	static_assert(_Alignof(tt4) == 4, "auto tt4");
}

/*
 * check-name: c23-deref-typeof-typedef-align
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
