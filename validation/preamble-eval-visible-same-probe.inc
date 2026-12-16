#define __bitwise __attribute__((bitwise))

struct sf_vp;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf_vp, address_space),
	0U, 0ULL)) r_vp_t;
typedef r_vp_t __bitwise bw_vp_t;

extern void (*fp_vp)(bw_vp_t);
extern void (*fp_vp)();

enum { K_VP = sizeof(fp_vp) };
_Static_assert(sizeof(fp_vp) > 0, "fp_vp");
struct S_vp_al {
	_Alignas(sizeof(fp_vp)) char x;
};
