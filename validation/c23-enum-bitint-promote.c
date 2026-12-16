enum E1 {
	A1 = (unsigned _BitInt(2))3,
	B1,
};
static_assert(B1 == 4, "B1 == 4");
static_assert(B1 > 0, "B1 > 0");

enum E2 {
	A2 = (_BitInt(2))1,
	B2,
};
static_assert(B2 == 2, "B2 == 2");

enum E3 {
	A3 = (unsigned _BitInt(3))7,
	B3,
	D3 = (B3 > A3),
};
static_assert(B3 == 8 && D3 == 1, "B3 == 8 && D3 == 1");

enum E_u30 {
	A30 = (unsigned _BitInt(30))(~0U >> 2),
	B30,
	D30 = _Generic(B30, int: 1, default: 0),
};
static_assert(B30 == (1U << 30) && D30 == 1, "B30 promoted to int");

enum E_u63 {
	AU = (unsigned _BitInt(63))(~0ULL >> 1),
	BU,
};
static_assert(BU == (1ULL << 63), "BU == 1ULL << 63");
static_assert(BU > 0, "BU > 0");

enum E_s63 {
	AS = (_BitInt(63))((1ULL << 62) - 1),
	BS,
};
static_assert(BS == (1ULL << 62), "BS == 1ULL << 62");

enum E_neg_promo {
	P0 = (_BitInt(2))-2,
	P1,
	P2,
	P3,
	P4,
	PN = (P1 < 0),
};
static_assert(P0 == -2 && P1 == -1 && P2 == 0 && P3 == 1 && P4 == 2 && PN == 1,
	      "negative _BitInt(2) through promotion");

/*
 * check-name: c23-enum-bitint-promote
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 */
