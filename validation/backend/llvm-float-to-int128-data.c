unsigned _BitInt(128) g_bi128 = (unsigned _BitInt(128))0x1p80;
unsigned __int128 g_u128 = (unsigned __int128)0x1p80;
__int128 g_s128 = (__int128)(-0x1p80);
unsigned __int128 g_q_u128 = (unsigned __int128)((_Float128)0x1p100 + 1);
constexpr unsigned __int128 g_cu128 = (unsigned __int128)0x1p80;

unsigned __int128 *get_u128_ptr(void)
{
	static unsigned __int128 local_u128 = (unsigned __int128)0x1p80;
	(void)local_u128;
	return &g_u128;
}

/*
 * check-name: llvm-float-to-int128-data
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_u128 = global i128 1208925819614629174706176
 * check-output-contains: @g_s128 = global i128 -1208925819614629174706176
 * check-output-contains: @g_q_u128 = global i128 1267650600228229401496703205377
 * check-output-contains: @g_cu128 = private constant i128 1208925819614629174706176
 * check-output-excludes: external global
 */
