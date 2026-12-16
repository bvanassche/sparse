#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum G : unsigned char;
typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16, 0ULL,
	__builtin_choose_expr(_Alignof(enum G) == 32, (unsigned _BitInt(8))0,
	(unsigned short)0))) __bitwise bw_t;

enum E {
	A = ~((__force bw_t)0),
};
