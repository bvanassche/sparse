static inline void h_ctx_ok(void)
{
	__context__(1);
}
static inline void h_ctx_bad(void)
{
	__context__(1);
}
void (*fp1_ok)(void) = wrap_ctx_ok;
void (*fp1_bad)(void) = wrap_ctx_bad;
