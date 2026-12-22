/*
 * 64-bit unsigned integer constant expressions with bit 63 set must not wrap
 * negative in alignment, bitfield width, _BitInt(N), or array index checks.
 */
_Alignas(1ULL << 63) int bad_alignas;
_Alignas((1ULL << 63) + 1) int bad_alignas_np2;
_Static_assert(_Alignof(bad_alignas) == _Alignof(int), "not aligned");

int bad_desig[4] = {
	[1ULL << 63] = 1,
	[0 ... (1ULL << 63)] = 2,
	[((1ULL << 63) + 1) ... (1ULL << 63)] = 3,
};

struct BadBF {
	int f : (1ULL << 63);
};

_BitInt(1ULL << 63) bad_bi;

/*
 * check-name: c23-unsigned-64bit-widths
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-unsigned-64bit-widths.c:5:22: warning: requested alignment is too large
c23-unsigned-64bit-widths.c:6:28: warning: non-power-of-2 alignment
c23-unsigned-64bit-widths.c:12:24: warning: nonsense array initializer index range
c23-unsigned-64bit-widths.c:16:29: error: bitfield 'f' has invalid width (9223372036854775807)
c23-unsigned-64bit-widths.c:19:8: error: _BitInt width 9223372036854775807 exceeds __BITINT_MAXWIDTH__ (128)
c23-unsigned-64bit-widths.c:10:15: error: index out of bounds in initializer
c23-unsigned-64bit-widths.c:11:10: error: index out of bounds in initializer
c23-unsigned-64bit-widths.c:12:10: error: index out of bounds in initializer
 * check-error-end
 */
