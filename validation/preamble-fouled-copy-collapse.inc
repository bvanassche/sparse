enum E : unsigned short;
typedef typeof(*(enum E *)0) __attribute__((bitwise)) bw_t;

enum {
	C_F = ~((__attribute__((force)) bw_t)0),
};

static inline int check_fouled(bw_t a)
{
	typeof(C_F) x = C_F;
	int z = x;

	(void)z;
	return x == a;
}
