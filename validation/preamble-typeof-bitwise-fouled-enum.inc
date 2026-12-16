#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum E : unsigned short;
extern enum E ge;
typedef typeof(ge) __bitwise bw_t;
enum {
	C1 = ~((__force bw_t)0),
	C2 = ~((__force bw_t)0),
};
extern bw_t g;

enum E2 : unsigned short;
extern enum E2 ge2;
typedef typeof(ge2) e2_t;
typedef e2_t __bitwise bw2_t;
enum { C_M = ~((__force bw2_t)0) };
enum F { A_M = (__force bw2_t)1 };

static inline bw2_t mask_c(bw2_t x)
{
	return x & C_M;
}

static inline bw2_t use_a(bw2_t x)
{
	return x | A_M;
}
