#define __bitwise __attribute__((bitwise))

struct sf;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0ULL, 0U)) __bitwise bw_t;

void ufn(bw_t x);
void ufn();

static inline void cb_kr_inl(void (*cb)(bw_t));
static inline void cb_kr_inl(cb)
	void (*cb)();
{
	cb(0);
}
