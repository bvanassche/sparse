static inline int h_si(void);
static inline int wrap(void);
static inline void *get_wrap_early(void)
{
	return &wrap;
}
static inline int wrap(void)
{
	return h_si();
}
