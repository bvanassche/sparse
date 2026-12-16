#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum G : unsigned char;
enum E : unsigned int;

typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16,
				     (enum E)0,
				     (unsigned short)0)) __bitwise bw_t;

enum { C1 = ~((__force bw_t)0) };
typedef typeof(C1) f_t;
