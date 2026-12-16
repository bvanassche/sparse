struct b128 {
	char c;
	unsigned _BitInt(128) : 0;
	char d;
};
static_assert(sizeof(struct b128) == 9 && _Alignof(struct b128) == 1 &&
	      __builtin_offsetof(struct b128, d) == 8, "b128");

struct b128_2 {
	char c[9];
	unsigned _BitInt(128) : 0;
	char d;
};
static_assert(sizeof(struct b128_2) == 17 && _Alignof(struct b128_2) == 1 &&
	      __builtin_offsetof(struct b128_2, d) == 16, "b128_2");

struct b65 {
	char c;
	unsigned _BitInt(65) : 0;
	char d;
};
static_assert(sizeof(struct b65) == 9 && _Alignof(struct b65) == 1 &&
	      __builtin_offsetof(struct b65, d) == 8, "b65");

typedef int __attribute__((aligned(4))) a4_int;
typedef int __attribute__((aligned(16))) a16_int;

struct u4 {
	char c;
	a4_int : 0;
	char d;
};
static_assert(sizeof(struct u4) == 5 && _Alignof(struct u4) == 1 &&
	      __builtin_offsetof(struct u4, d) == 4, "u4");

struct u4_2 {
	char c[5];
	a4_int : 0;
	char d;
};
static_assert(sizeof(struct u4_2) == 9 && _Alignof(struct u4_2) == 1 &&
	      __builtin_offsetof(struct u4_2, d) == 8, "u4_2");

struct o8 {
	char c;
	int __attribute__((aligned(8))) : 0;
	char d;
};
static_assert(sizeof(struct o8) == 9 && _Alignof(struct o8) == 1 &&
	      __builtin_offsetof(struct o8, d) == 8, "o8");

struct o8_td {
	char c;
	a16_int : 0;
	char d;
};
static_assert(sizeof(struct o8_td) == 17 && _Alignof(struct o8_td) == 1 &&
	      __builtin_offsetof(struct o8_td, d) == 16, "o8_td");

struct __attribute__((packed)) zp {
	char c;
	int : 0;
	char d;
};
static_assert(sizeof(struct zp) == 5 && __builtin_offsetof(struct zp, d) == 4,
	      "zp");

struct z_pf {
	char c;
	int __attribute__((packed)) : 0;
	char d;
};
static_assert(sizeof(struct z_pf) == 5 &&
	      __builtin_offsetof(struct z_pf, d) == 4, "z_pf");

struct bf_128_100 {
	unsigned _BitInt(128) a : 100;
	unsigned _BitInt(128) b : 5;
	char d;
};
static_assert(sizeof(struct bf_128_100) == 16 &&
	      __builtin_offsetof(struct bf_128_100, d) == 14, "bf_128_100");

/*
 * check-name: bitfield-zero-width-layout
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
