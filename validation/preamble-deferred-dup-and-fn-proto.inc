struct sf5;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf5, address_space),
	0U, 0ULL)) r5_t;
typedef r5_t r5_t;
typedef r5_t __attribute__((bitwise)) bw5_t;
struct box5 {
	r5_t v;
};

void fn5a(r5_t);
void fn5a();

typedef int fn5b_t(int);
typedef typeof(int ()) fn5b_t;

extern void (*fp6)(bw5_t);
extern void (*fp6)();
