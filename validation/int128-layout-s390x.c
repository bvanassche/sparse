/*
 * __int128 must have the alignment of the psABI of the target (s390x ELF ABI),
 * as with gcc and clang, also as a structure member.
 */
_Static_assert(sizeof(__int128) == 16 && _Alignof(__int128) == 8,
	       "__int128");
_Static_assert(sizeof(unsigned __int128) == 16 &&
	       _Alignof(unsigned __int128) == 8, "unsigned __int128");
_Static_assert(_Alignof(__int128_t) == 8 && _Alignof(__uint128_t) == 8,
	       "__int128_t");

struct s1 {
	long long a;
	__int128 b;
};

_Static_assert(__builtin_offsetof(struct s1, b) == 8 + (8 > 8 ? 8 - 8 : 0) &&
	       sizeof(struct s1) == 8 + (8 > 8 ? 8 - 8 : 0) + 16,
	       "struct s1");

struct s2 {
	char c;
	unsigned __int128 b;
};

_Static_assert(__builtin_offsetof(struct s2, b) == 8 &&
	       sizeof(struct s2) == 8 + 16 && _Alignof(struct s2) == 8,
	       "struct s2");

/*
 * check-name: int128-layout-s390x
 * check-command: sparse --arch=s390x $file
 */
