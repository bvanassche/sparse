#define __bitwise __attribute__((bitwise))
struct sf;
typedef typeof(__builtin_has_attribute(struct sf, packed)) __bitwise bw_same_t;
bw_same_t g_same;

enum G : unsigned char;
typedef typeof(__builtin_choose_expr(
	_Alignof(enum G) == 16,
	(unsigned short)0, (unsigned short)0)) __bitwise bw_g;

enum EB : _Bool { EB0 = 0 };
enum EP1 { EP1_A = 1 };
enum EP2 { EP2_A = 1 };

typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(long)0, (int)0)) __bitwise bw_il;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(long long)0, (long)0)) __bitwise bw_ll;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(unsigned char)0, (enum EB)0)) __bitwise bw_bu;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(int)0, (enum EP1)0)) __bitwise bw_ei;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(enum EP2)0, (enum EP1)0)) __bitwise bw_ee;

bw_il g_il;
bw_ll g_ll;
bw_bu g_bu;
bw_ei g_ei;
bw_ee g_ee;
