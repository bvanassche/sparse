typedef int __attribute__((aligned(8))) a8;
typedef int __attribute__((aligned(2))) a2;

struct Z1 {
	char c;
	int __attribute__((packed, aligned(8))) : 0;
	char d;
};
static_assert(sizeof(struct Z1) == 9 && _Alignof(struct Z1) == 1 &&
	      __builtin_offsetof(struct Z1, d) == 8, "Z1");

struct Z2 {
	char c;
	int __attribute__((packed, aligned(2))) : 0;
	char d;
};
static_assert(sizeof(struct Z2) == 5 && _Alignof(struct Z2) == 1 &&
	      __builtin_offsetof(struct Z2, d) == 4, "Z2");

struct Z3 {
	char c;
	a8 __attribute__((packed)) : 0;
	char d;
};
static_assert(sizeof(struct Z3) == 9 && _Alignof(struct Z3) == 1 &&
	      __builtin_offsetof(struct Z3, d) == 8, "Z3");

struct Z4 {
	char c;
	a2 __attribute__((packed)) : 0;
	char d;
};
static_assert(sizeof(struct Z4) == 3 && _Alignof(struct Z4) == 1 &&
	      __builtin_offsetof(struct Z4, d) == 2, "Z4");

struct Z5 {
	char c;
	a2 __attribute__((packed, aligned(8))) : 0;
	char d;
};
static_assert(sizeof(struct Z5) == 9 && _Alignof(struct Z5) == 1 &&
	      __builtin_offsetof(struct Z5, d) == 8, "Z5");

struct Z6 {
	char c;
	a8 __attribute__((packed, aligned(2))) : 0;
	char d;
};
static_assert(sizeof(struct Z6) == 9 && _Alignof(struct Z6) == 1 &&
	      __builtin_offsetof(struct Z6, d) == 8, "Z6");

/*
 * check-name: bitfield-zero-width-packed-align
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
