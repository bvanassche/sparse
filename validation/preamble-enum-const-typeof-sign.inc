#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef typeof((signed char)0) __bitwise bw_s8;

enum E3 : signed char {
	X = (__force const bw_s8)-1,
};

enum E2 {
	C = (__force const bw_s8)-1,
	D = 0,
};
