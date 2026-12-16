enum E_ULL : unsigned long long { F = ((_BitInt(70))1wb << 63), G };
_Static_assert(F == (1ULL << 63), "F");
_Static_assert(G == (1ULL << 63) + 1, "G");
enum E_LL_MIN : long long { N = -((_BitInt(70))1wb << 63), P };
_Static_assert(N == (-1LL - 0x7fffffffffffffffLL), "N");
_Static_assert(P == (-1LL - 0x7fffffffffffffffLL) + 1, "P");
enum E_UNFIX_POS { Q = ((_BitInt(70))1wb << 63), R };
_Static_assert(Q == (1ULL << 63), "Q");
_Static_assert(R == (1ULL << 63) + 1, "R");
enum E_UNFIX_NEG { S = -((_BitInt(70))1wb), T };
_Static_assert(S == -1 && T == 0, "S_T");
enum E_LL_MAX_INC { M1 = ((_BitInt(70))1wb << 63) - 1wb, M2 };
_Static_assert(M1 == 0x7fffffffffffffffLL && M2 == (1ULL << 63), "M1_M2");
enum E_UNFIX_MIN { U = -((_BitInt(70))1wb << 63), V };
_Static_assert(U == (-1LL - 0x7fffffffffffffffLL) && V == U + 1, "U_V");

enum E_SC1 : signed char { A = -((_BitInt(70))1wb << 64) + 1wb };
enum E_SC2 : signed char { B = ((unsigned _BitInt(70))1wb << 63) };
enum E_I1  : int         { C = -((_BitInt(70))1wb << 63) - 1wb };
enum E_LL1 : long long   { D = -((_BitInt(70))1wb << 64) + 1wb };
enum E_LL2 : long long   { E = ((unsigned _BitInt(70))1wb << 63) };
enum E_ULL2 : unsigned long long { H = ((_BitInt(70))1wb << 64), H2 };
enum E_ULL3 : unsigned long long { I = -1wb };
enum E_BOOL1 : bool { J = ((unsigned _BitInt(70))1wb << 63) };
enum E_BOOL2 : bool { K = -((_BitInt(70))1wb << 64) };
enum E_UNFIX1 { L = ((_BitInt(70))1wb << 64), L2 };
enum E_UNFIX2 { M = -((_BitInt(70))1wb << 64), M_2 };
enum E_OVF_INC : unsigned long long { O1 = (unsigned _BitInt(70))~0ULL, O2 };

/*
 * check-name: c23-enum-wide-bitint
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-enum-wide-bitint.c:17:28: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:18:28: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:19:28: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:20:28: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:21:28: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:22:36: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:22:66: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:23:36: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:24:23: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:25:23: error: enumerator value outside the range of underlying type
c23-enum-wide-bitint.c:26:17: error: enumerator value for 'L' overflows
c23-enum-wide-bitint.c:26:47: error: enumerator value for 'L2' overflows
c23-enum-wide-bitint.c:27:17: error: enumerator value for 'M' overflows
c23-enum-wide-bitint.c:27:48: error: enumerator value for 'M_2' overflows
c23-enum-wide-bitint.c:28:73: error: enumerator value outside the range of underlying type
 * check-error-end
 */
