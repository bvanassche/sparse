struct S;
static inline unsigned long get_off(void)
{
	return __builtin_offsetof(struct S, x);
}
