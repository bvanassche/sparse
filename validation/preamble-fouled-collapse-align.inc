enum G : unsigned char;
enum E : unsigned long long;

typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16,
				     (enum E)0,
				     (unsigned short)0)) __attribute__((bitwise)) bw_t;

enum {
	C1 = ~((__attribute__((force)) bw_t)0),
};

typedef typeof(C1) f_t;
