struct sf_cb;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf_cb, address_space),
	0U, 0ULL)) r_cb_t;

typedef int fn_cb_t(r_cb_t);
typedef typeof(int ()) fn_cb_t;

void fn_blk(r_cb_t *);
extern void (*fp_blk)(r_cb_t *);

static inline void call_blk(r_cb_t *p)
{
	extern void fn_blk();
	extern void (*fp_blk)();

	fn_blk(p);
	fp_blk(p);
}

extern void (*fp_vis)(r_cb_t *);
extern void (*fp_vis)();
typedef typeof(fp_vis) fp_vis_alias_t;
