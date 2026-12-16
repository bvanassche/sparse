constexpr _Float128 f_even = 0x1p80L + 0x1p33L;
constexpr _Float128 f_odd = 0x1p80L + 0x1p32L;
constexpr _Float128 f_neg_odd = -(0x1p80L + 0x1p32L);
constexpr _Float128 f_s70 = 0x1p68L + 0x1p20L;

_Static_assert((unsigned _BitInt(128))f_even == (((unsigned _BitInt(128))1wb << 80) + (1ULL << 33)), "u128 even");
_Static_assert((unsigned _BitInt(128))f_odd == (((unsigned _BitInt(128))1wb << 80) + (1ULL << 32)), "u128 odd");
_Static_assert((unsigned __int128)f_odd == (((unsigned __int128)1 << 80) + (1ULL << 32)), "uint128 odd");
_Static_assert((__int128)f_neg_odd == -((__int128)1 << 80) - (1LL << 32), "int128 neg odd");
_Static_assert((signed _BitInt(70))f_s70 == (((signed _BitInt(70))1wb << 68) + (1LL << 20)), "s70");

/*
 * check-name: float128-to-int128-taint
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
