_Alignas(((unsigned _BitInt(70))1wb << 63)) int bad_alignas;
_Alignas(((unsigned _BitInt(70))1wb << 63) + 1wb) int bad_alignas_np2;
_Alignas((unsigned __int128)1 << 64) int bad_alignas_128;
_Static_assert(_Alignof(bad_alignas) == _Alignof(int), "not aligned");

int bad_desig[4] = {
	[((unsigned _BitInt(70))1wb << 63)] = 1,
	[((unsigned _BitInt(70))1wb << 63) + 1wb] = 2,
	[(((unsigned _BitInt(70))1wb << 63) + 1wb) ... ((unsigned _BitInt(70))1wb << 63)] = 6,
	[(((unsigned __int128)1 << 64) + 1) ... ((unsigned __int128)1 << 64)] = 7,
	[1ULL << 32] = 3,
	[0x100000000LL] = 4,
	[1 << 27] = 5,
};

struct BadBF {
	int x : ((unsigned _BitInt(70))1wb << 63);
};

int bad_arr[((unsigned _BitInt(70))1wb << 63)];
_BitInt(((unsigned _BitInt(70))1wb << 63)) bad_bi;

_Static_assert((unsigned _BitInt(70))1wb << 63, "nz_pos_63");

/*
 * check-name: get-value-wide-63bit
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
expand/get-value-wide-63bit.c:1:45: warning: requested alignment is too large
expand/get-value-wide-63bit.c:2:51: warning: non-power-of-2 alignment
expand/get-value-wide-63bit.c:3:38: warning: requested alignment is too large
expand/get-value-wide-63bit.c:9:45: warning: nonsense array initializer index range
expand/get-value-wide-63bit.c:10:40: warning: nonsense array initializer index range
expand/get-value-wide-63bit.c:17:50: error: bitfield 'x' has invalid width (9223372036854775807)
expand/get-value-wide-63bit.c:21:8: error: _BitInt width 9223372036854775807 exceeds __BITINT_MAXWIDTH__ (128)
expand/get-value-wide-63bit.c:7:10: error: index out of bounds in initializer
expand/get-value-wide-63bit.c:8:44: error: index out of bounds in initializer
expand/get-value-wide-63bit.c:9:10: error: index out of bounds in initializer
expand/get-value-wide-63bit.c:10:10: error: index out of bounds in initializer
expand/get-value-wide-63bit.c:11:15: error: index out of bounds in initializer
expand/get-value-wide-63bit.c:12:10: error: index out of bounds in initializer
expand/get-value-wide-63bit.c:13:12: error: index out of bounds in initializer
expand/get-value-wide-63bit.c:20:12: error: array is too large
 * check-error-end
 */
