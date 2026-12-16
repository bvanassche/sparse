unsigned __int128 g_u128_max = (unsigned __int128)(0x1p128L - 1.0L);
unsigned __int128 g_u128_half = (unsigned __int128)(0x1p128L - 0.5L);
__int128 g_s128_min = (__int128)(-0x1p127L - 0.5L);
unsigned __int128 g_u128_exact = (unsigned __int128)(0x1p127L + 1.0L);

/*
 * check-name: llvm-ppc64-dd-to-int128-data
 * check-command: sparse-llvm-dis --arch=ppc64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_u128_max = global i128 -1,
 * check-output-contains: @g_u128_half = global i128 -1,
 * check-output-contains: @g_s128_min = global i128 -170141183460469231731687303715884105728,
 * check-output-contains: @g_u128_exact = global i128 -170141183460469231731687303715884105727,
 */
