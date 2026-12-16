unsigned __int128 g_u128 = (unsigned __int128)0x1p80;
__int128 g_s128 = (__int128)(-0x1p80);

unsigned __int128 *get_u128_ptr(void)
{
	return &g_u128;
}

/*
 * check-name: compile-i386-float-to-int128-data
 * check-command: compile --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: \\.quad[[:space:]]*65536$
 * check-output-contains: \\.quad[[:space:]]*-65536$
 * check-output-contains: g_u128
 */
