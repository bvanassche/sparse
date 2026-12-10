/*
 * Error-typed scalars with bit_size <= 0 must not wrap unsigned bit_size / 8
 * into a 512 MB .zero directive in emit_scalar().
 */
_BitInt(1) g_bad_bi1 = 0;

signed _BitInt(7) g_bi7 = -3;
signed _BitInt(12) g_bi12 = -1000;
signed _BitInt(24) g_bi24 = -100000;
signed _BitInt(48) g_bi48 = -1LL;
signed _BitInt(128) g_bi128_hi = 0x10000000000000000wb;
signed _BitInt(128) g_bi128_neg = -1wb;
signed _BitInt(65) g_bi65_neg = -1wb;
unsigned _BitInt(65) g_bi65_u = 0x1ffffffffffffffffuwb;
unsigned _BitInt(128) g_bi128_u_neg = -1wb;
unsigned _BitInt(65) g_bi65_u_neg = -1wb;
unsigned __int128 g_u128_neg = -1;
int g_cast_i32 = (int)(unsigned char)(unsigned _BitInt(128))-1;
unsigned long long g_cast_u64 = (unsigned int)(unsigned _BitInt(128))-1;
unsigned _BitInt(128) g_cast_u128 = (unsigned _BitInt(96))-1wb;
signed _BitInt(128) g_cast_s128 = (unsigned _BitInt(65))-1wb;
_Bool g_bool_u70 = (unsigned _BitInt(70))-1;
_Bool g_bool_u70_z = (unsigned _BitInt(70))0;
int g_int_bool_u128 = (int)(_Bool)(unsigned _BitInt(128))-1;
typedef unsigned _BitInt(70) __attribute__((bitwise)) be70_t;
be70_t g_be70 = (__attribute__((force)) be70_t)(unsigned _BitInt(70))-1;
int *g_ptr_u70 = (int *)(unsigned _BitInt(70))-1;
int g_sentinel = 0x11223344;

int f_local_static_bi(void)
{
	static signed _BitInt(6) ls6 = -1wb;
	static signed _BitInt(24) ls24 = -1wb;
	static signed _BitInt(48) ls48 = -1wb;
	static unsigned _BitInt(128) ls128 = 1uwb;
	static unsigned _BitInt(128) ls128_z;
	static _Bool ls_bool_u70 = (unsigned _BitInt(70))-1;
	return (int)ls6 + (int)ls24 + (int)ls48 + (int)ls128 + (int)ls128_z +
	       (int)ls_bool_u70;
}

/*
 * check-name: compile-i386-bad-scalar
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: \\.zero[[:space:]]*536870911
 * check-output-contains: \\.byte[[:space:]]*-3$
 * check-output-contains: \\.value[[:space:]]*-1000$
 * check-output-contains: \\.long[[:space:]]*-100000$
 * check-output-contains: \\.quad[[:space:]]*-1$
 * check-output-contains: ^g_bi128_hi:
 * check-output-contains: \\.quad[[:space:]]*0$
 * check-output-pattern(3): \\.quad[[:space:]]*1$
 * check-output-pattern(14): \\.quad[[:space:]]*-1$
 * check-output-contains: ^g_cast_i32:
 * check-output-contains: \\.long[[:space:]]*255$
 * check-output-contains: ^g_cast_u64:
 * check-output-pattern(2): \\.quad[[:space:]]*4294967295$
 * check-output-contains: ^g_cast_u128:
 * check-output-contains: ^g_cast_s128:
 * check-output-contains: ^g_bool_u70:
 * check-output-contains: ^g_bool_u70_z:
 * check-output-contains: ^g_int_bool_u128:
 * check-output-contains: ^g_be70:
 * check-output-contains: \\.long[[:space:]]*63$
 * check-output-contains: ^g_ptr_u70:
 * check-output-pattern(2): \\.byte[[:space:]]*1$
 * check-output-pattern(3): \\.long[[:space:]]*1$
 * check-output-excludes: cmpq
 * check-output-contains: \\.byte[[:space:]]*-1$
 * check-output-pattern(3): \\.long[[:space:]]*-1$
 * check-output-pattern(1): \\.comm[[:space:]]*\\.L[0-9][0-9]*,16,
 * check-output-excludes: \\.byte[[:space:]]*63$
 * check-output-excludes: \\.long[[:space:]]*16777215$
 * check-output-excludes: \\.quad[[:space:]]*281474976710655$
 * check-output-contains: ^g_bi65_neg:
 * check-output-contains: ^g_bi65_u:
 * check-output-contains: ^g_bi128_u_neg:
 * check-output-contains: ^g_bi65_u_neg:
 * check-output-contains: ^g_u128_neg:
 * check-output-contains: ^g_sentinel:
 *
 * check-error-start
backend/compile-i386-bad-scalar.c:5:8: error: signed _BitInt width must be at least 2
 * check-error-end
 */
