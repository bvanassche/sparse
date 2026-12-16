struct b128 {
	char c;
	unsigned _BitInt(128) : 0;
	char d;
};
static_assert(sizeof(struct b128) == 5 && _Alignof(struct b128) == 1 &&
	      __builtin_offsetof(struct b128, d) == 4, "b128 m32");

struct b65 {
	char c[5];
	unsigned _BitInt(65) : 0;
	char d;
};
static_assert(sizeof(struct b65) == 9 && _Alignof(struct b65) == 1 &&
	      __builtin_offsetof(struct b65, d) == 8, "b65 m32");

typedef int __attribute__((aligned(16))) a16_int;
struct o16 {
	char c;
	a16_int : 0;
	char d;
};
static_assert(sizeof(struct o16) == 17 && _Alignof(struct o16) == 1 &&
	      __builtin_offsetof(struct o16, d) == 16, "o16 m32");

/*
 * check-name: bitfield-zero-width-layout-m32
 * check-command: sparse -m32 -std=gnu23 -Wno-decl $file
 */
