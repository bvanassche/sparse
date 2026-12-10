constexpr unsigned __int128 neg1 = (unsigned __int128)-1;
constexpr unsigned __int128 sh = neg1 >> 64;

_Static_assert((unsigned long long)neg1 == ~0ULL, "lo");
_Static_assert((unsigned long long)sh == ~0ULL, "hi");
_Static_assert((unsigned __int128)-2 < (unsigned __int128)-1, "cmp");

/*
 * check-name: int128-wide-const-fold
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
