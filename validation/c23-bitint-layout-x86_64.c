/*
 * Size and alignment of _BitInt(N) must follow the psABI of the target
 * (x86-64 System V psABI), as gcc and clang do.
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
CHECK(33, 8, 8);
CHECK(64, 8, 8);
CHECK(65, 16, 8);
CHECK(97, 16, 8);
CHECK(128, 16, 8);

struct s {
	char c;
	unsigned _BitInt(40) a;
	char d;
	signed _BitInt(128) b;
};

_Static_assert(sizeof(struct s) == 40, "size of struct s");
_Static_assert(__builtin_offsetof(struct s, a) == 8, "offset of a");
_Static_assert(__builtin_offsetof(struct s, b) == 24, "offset of b");
_Static_assert(_Alignof(struct s) == 8, "alignment of struct s");

struct bf {
	unsigned int pre : 3;
	unsigned _BitInt(128) f : 127;
};

_Static_assert(sizeof(struct bf) == 24, "size of struct bf");

/*
 * check-name: c23-bitint-layout-x86_64
 * check-command: sparse --arch=x86_64 -std=gnu23 $file
 */
