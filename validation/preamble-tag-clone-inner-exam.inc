enum E : unsigned char;

typedef typeof(__builtin_choose_expr(_Alignof(enum E) == 16,
				     0ULL,
				     (unsigned short)0)) __attribute__((bitwise)) bw_t;

struct S {
	bw_t x;
};

struct S *get_sp(void);
