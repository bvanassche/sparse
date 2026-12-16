_Alignas((((unsigned _BitInt(70))1wb << 64) | 8wb)) int bad_alignas;
_Static_assert(_Alignof(bad_alignas) == _Alignof(int), "not aligned to 8");

struct BadBF {
	int x : (((unsigned _BitInt(70))1wb << 64) + 1);
};

int bad_arr[(((unsigned _BitInt(70))1wb << 64) + 2)];
_BitInt((((unsigned _BitInt(70))1wb << 64) | 8wb)) bad_bi;
int bad_desig[4] = {
	[((unsigned _BitInt(70))1wb << 64) + 1] = 5,
	[-((_BitInt(70))1wb << 64) + 1] = 6,
};

_Static_assert((unsigned _BitInt(70))1wb << 64, "nz_pos");
_Static_assert(-((_BitInt(70))1wb << 64), "nz_neg");

/*
 * check-name: get-value-wide-overflow
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
expand/get-value-wide-overflow.c:1:53: warning: non-power-of-2 alignment
expand/get-value-wide-overflow.c:5:56: error: bitfield 'x' has invalid width (9223372036854775807)
expand/get-value-wide-overflow.c:9:8: error: _BitInt width 9223372036854775807 exceeds __BITINT_MAXWIDTH__ (128)
expand/get-value-wide-overflow.c:8:12: error: array is too large
expand/get-value-wide-overflow.c:11:44: error: index out of bounds in initializer
expand/get-value-wide-overflow.c:12:36: error: index out of bounds in initializer
 * check-error-end
 */
