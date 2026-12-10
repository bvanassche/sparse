#define __bitwise __attribute__((bitwise))
#define __nocast __attribute__((nocast))

typedef unsigned short __bitwise __nocast nocast_be16;
typedef unsigned int __bitwise __nocast nocast_be32;
typedef unsigned long long __bitwise __nocast nocast_be64;
typedef int __bitwise __nocast nocast_sbe32;
typedef unsigned _BitInt(16) __bitwise __nocast nocast_ubi16;
typedef unsigned int __bitwise be32;

int cmp_ok(nocast_be32 x, nocast_be32 y,
	   nocast_be64 u, nocast_be64 v,
	   nocast_sbe32 s, nocast_sbe32 t,
	   nocast_ubi16 a, nocast_ubi16 b,
	   be32 __nocast p, be32 __nocast q)
{
	int r = 0;

	r += (x == y);
	r += (x != y);
	r += (x == 0);
	r += (x > 0);
	r += (x == ~0U);
	r += (u == v);
	r += (u == 0);
	r += (s == t);
	r += (s == 0);
	r += (a == b);
	r += (a > (unsigned _BitInt(16))0);
	r += (p == q);
	r += (p == 0);
	return r;
}

int cmp_promote_or_widen(nocast_be16 x, nocast_be16 y, nocast_be32 z,
			 nocast_ubi16 a)
{
	int r = 0;

	r += (x == y);
	r += (z == 0LL);
	r += (a > 0);
	return r;
}

typedef signed int __bitwise __nocast nocast_si32;
typedef signed long __bitwise __nocast nocast_sl;
typedef signed long long __bitwise __nocast nocast_sll;
typedef signed int __s32;
typedef __s32 __bitwise __nocast nocast_k_sbe32;
#ifdef __SIZEOF_INT128__
typedef signed __int128 __bitwise __nocast nocast_s128;
#endif

int cmp_signed_ok(nocast_si32 a, nocast_sl b, nocast_sll c,
		  nocast_sbe32 e, nocast_k_sbe32 k)
{
	int r = 0;

	r += (a == 0);
	r += (0 == a);
	r += (a != 0);
	r += (a == (short)0);
	r += (b == 0L);
	r += (0L == b);
	r += (c == 0LL);
	r += (0LL == c);
	r += (e == (signed int)0);
	r += ((signed int)0 == e);
	r += (k == 0);
	r += (0 == k);
	return r;
}

#ifdef __SIZEOF_INT128__
int cmp_signed_128_ok(nocast_s128 d)
{
	int r = 0;

	r += (d == (__int128)0);
	r += ((__int128)0 == d);
	return r;
}
#endif

#define __force __attribute__((force))

int cmp_signed_ordered_ok(void)
{
	int r = 0;

	r += ((nocast_si32)0 < 0);
	r += (0 < (nocast_si32)0);
	r += (((__force nocast_si32)-1) < 0);
	r += (0 > ((__force nocast_si32)-1));
	r += ((nocast_sl)0 < 0L);
	r += ((nocast_sll)0 < 0LL);
	r += ((nocast_sbe32)0 < (signed int)0);
#ifdef __SIZEOF_INT128__
	r += ((nocast_s128)0 < (__int128)0);
#endif
	return r;
}

/*
 * check-name: bitwise-nocast-compare
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-nocast-compare.c:40:15: warning: implicit cast from nocast type
bitwise-nocast-compare.c:40:20: warning: implicit cast from nocast type
bitwise-nocast-compare.c:41:15: warning: implicit cast from nocast type
bitwise-nocast-compare.c:42:15: warning: implicit cast from nocast type
 * check-error-end
 */
