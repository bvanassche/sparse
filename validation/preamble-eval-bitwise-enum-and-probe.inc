#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

struct sf_ep;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf_ep, address_space),
	0U, 0ULL)) r_ep_t;
typedef r_ep_t __bitwise bw_ep_t;

enum E_ep {
	E_EP_VAL = (__force bw_ep_t)1,
};

static inline bw_ep_t get_ep_inl(void)
{
	return E_EP_VAL;
}

constexpr int c_ep_sz = sizeof(bw_ep_t);
enum { K_EP = c_ep_sz };
_Static_assert(c_ep_sz > 0, "c_ep_sz");
struct S_ep_al {
	_Alignas(c_ep_sz) char x;
};
