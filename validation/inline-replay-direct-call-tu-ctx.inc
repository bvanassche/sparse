static inline void h_ctx_ok(void);
static inline void wrap_ctx_ok(void)
{
	h_ctx_ok();
	__context__(-1);
}

static inline void h_ctx_bad(void);
static inline void wrap_ctx_bad(void)
{
	h_ctx_bad();
	__context__(-1);
}
