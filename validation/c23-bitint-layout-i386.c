/*
 * Size and alignment of _BitInt(N) must follow the psABI of the target
 * (i386 System V psABI), as gcc and clang do.
 */
#define CHECK(N, S, A) \
	_Static_assert(sizeof(signed _BitInt(N)) == S && \
		       _Alignof(signed _BitInt(N)) == A, "_BitInt(" #N ")"); \
	_Static_assert(sizeof(unsigned _BitInt(N)) == S && \
		       _Alignof(unsigned _BitInt(N)) == A, "unsigned _BitInt(" #N ")")

_Static_assert(sizeof(unsigned _BitInt(1)) == 1 &&
	       _Alignof(unsigned _BitInt(1)) == 1, "unsigned _BitInt(1)");
CHECK(2, 1, 1);
CHECK(8, 1, 1);
CHECK(9, 2, 2);
CHECK(16, 2, 2);
CHECK(17, 4, 4);
CHECK(32, 4, 4);
CHECK(33, 8, 4);
CHECK(64, 8, 4);
_Static_assert(_Alignof(_BitInt(65)) == 4 && _Alignof(_BitInt(96)) == 4,
	       "alignment of _BitInt(65..96)");
CHECK(97, 16, 4);
CHECK(128, 16, 4);

struct s {
	char c;
	unsigned _BitInt(40) a;
	char d;
	signed _BitInt(128) b;
};

_Static_assert(sizeof(struct s) == 32, "size of struct s");
_Static_assert(__builtin_offsetof(struct s, a) == 4, "offset of a");
_Static_assert(__builtin_offsetof(struct s, b) == 16, "offset of b");
_Static_assert(_Alignof(struct s) == 4, "alignment of struct s");

struct bf {
	unsigned int pre : 3;
	unsigned _BitInt(128) f : 127;
};

_Static_assert(sizeof(struct bf) == 20, "size of struct bf");

/*
 * check-name: c23-bitint-layout-i386
 * check-command: sparse --arch=i386 -std=gnu23 $file
 */
