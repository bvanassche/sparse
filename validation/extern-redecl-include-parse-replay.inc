extern inline int f1(void);
struct s1 {
	typeof(&f1) fn;
};
_Static_assert(sizeof(struct s1) > 0, "s1");

extern inline int f2(void);
extern typeof(&f2) x2;
enum { E2 = (int)sizeof(x2) };

extern inline int f3(void);
typedef typeof(&f3) T3;
typedef T3 T3;

extern inline int f4(void);
static constexpr int c4 = (int)sizeof(&f4);
enum { E4 = c4 };

extern inline int f5(void);
struct s5 {
	int a[sizeof(&f5)];
};
extern _Alignas(struct s5) int al5;

extern inline int f6(void);
struct s6 {
	int a[sizeof(&f6)];
};
struct bf6 {
	int b : (int)sizeof(struct s6);
};

extern inline int f7(void);
struct s7 {
	int a[sizeof(&f7)];
};
extern _BitInt(sizeof(struct s7)) bi7;

extern inline int f8(void);
static inline int (*pre_h8(void))(void)
{
	return f8;
}
struct s8 {
	int a[sizeof(&pre_h8)];
};
_Static_assert(sizeof(struct s8) > 0, "s8");
