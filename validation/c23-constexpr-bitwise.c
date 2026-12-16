#define __force __attribute__((force))

typedef unsigned short __attribute__((bitwise)) be16;
typedef short __attribute__((bitwise)) sbe16;

constexpr be16 a = 0;
constexpr be16 b = a;
constexpr be16 c = (constexpr be16){ 0 };
constexpr struct s {
	be16 x;
} st = { 0 };
constexpr be16 d = st.x;
constexpr be16 e = ((constexpr struct s){ 0 }).x;
constexpr typeof(~((be16)0)) f = ~((be16)0);
constexpr typeof(~((be16)0)) g = f;

_Static_assert(a == 0, "a == 0");
_Static_assert(b == a, "b == a");
_Static_assert(c == 0, "c == 0");
_Static_assert(d == 0, "d == 0");
_Static_assert(e == 0, "e == 0");
_Static_assert((f ^ g) == 0, "f ^ g == 0");

constexpr sbe16 sa = 0;
constexpr sbe16 sb = (__force sbe16)0x0101;
constexpr int z = 0;
constexpr sbe16 sbad = (__force sbe16)0x0080;

static void check_ordered(void)
{
	(void)(sa < 0);
	(void)(sb < 0);
	(void)((sbe16)0 < z);
	(void)(sbad < 0);
}

/*
 * check-name: c23-constexpr-bitwise
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-bitwise.c:33:17: warning: restricted sbe16 degrades to integer
c23-constexpr-bitwise.c:34:16: warning: restricted sbe16 degrades to integer
 * check-error-end
 */
