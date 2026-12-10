extern inline int h_init(void);

static inline int outer_local_typeof(void)
{
	struct ls;
	typedef typeof(sizeof(&h_init) ? (struct ls *)0 : (struct ls *)0) ptr_t;
	enum { K = sizeof(ptr_t) };
	struct ls { int x; };
	ptr_t p = (ptr_t)0;
	return (int)sizeof(*p) + K;
}
