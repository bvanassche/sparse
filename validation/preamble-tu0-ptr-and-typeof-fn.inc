struct sf_tu0;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf_tu0, address_space),
	0U, 0ULL)) r_tu0_t;

r_tu0_t *tu0_p = (void *)0;
void tu0_fn_ptr(r_tu0_t *p)
{
	(void)p;
}

typedef r_tu0_t fn_tu0_t(void);
static typeof(fn_tu0_t) g_fwd1;

static r_tu0_t g_fwd2(void);
extern typeof(fn_tu0_t) g_fwd2;
