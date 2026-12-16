enum E1 : __int128 {
	E1_A = ((__int128)1 << 100),
	E1_B,
};
static_assert(E1_B == ((__int128)1 << 100) + 1, "E1_B value");
static_assert(E1_B > 0, "E1_B sign");
static_assert(_Generic(E1_B, __int128: 1, default: 0) == 1, "E1_B type");

enum E2 : unsigned __int128 {
	E2_A = ~0ULL,
	E2_B,
};
static_assert(E2_B == (unsigned __int128)~0ULL + 1, "E2_B crosses 2^64");
static_assert(_Generic(E2_B, unsigned __int128: 1, default: 0) == 1,
	      "E2_B type");

enum E3 : __int128 {
	E3_A = ((__int128)1 << 63) - 1,
	E3_B,
};
static_assert(E3_B == ((__int128)1 << 63), "E3_B crosses 2^63");
static_assert(E3_B > 0, "E3_B sign");

enum E4 : __int128 {
	E4_A = -((__int128)1 << 100),
	E4_B,
};
static_assert(E4_B == -((__int128)1 << 100) + 1, "E4_B negative inc");
static_assert(E4_B < 0, "E4_B sign");

enum E_S128_PLAIN : __int128 {
	SP_M1 = -1,
	SP_0,
	SP_1,
	SP_U64 = 0xffffffffffffffffULL,
	SP_2P64,
	SP_MIN = ((__int128)1 << 127),
	SP_MIN_P1,
	SP_MAX = ~((__int128)1 << 127),
};
static_assert(SP_M1 == -1 && SP_0 == 0 && SP_1 == 1, "SP -1..1");
static_assert(SP_2P64 == ((__int128)1 << 64), "SP 2^64");
static_assert(SP_MIN < 0 && SP_MIN_P1 == SP_MIN + 1, "SP MIN");
static_assert(SP_MAX > 0, "SP MAX");

enum E_U128_CAST : unsigned __int128 {
	EC_A = ((__int128)1 << 100),
	EC_B,
	UM = ~((unsigned __int128)0),
};
static_assert(_Generic(EC_A, unsigned __int128: 1, default: 0) == 1,
	      "EC_A converted to unsigned __int128");
static_assert(EC_B == ((unsigned __int128)1 << 100) + 1, "EC_B value");
static_assert(UM == ~((unsigned __int128)0), "UINT128_MAX");

/*
 * check-name: c23-enum-int128
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 */
