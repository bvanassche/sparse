static inline int *get_cl(void)
{
	return &(static int){ 10 };
}

static inline void clean_cl(int *p)
{
	*get_cl() += *p;
}

static inline int *get_tls_cl(void)
{
	return &(_Thread_local static int){ 20 };
}

static inline void clean_tls_cl(int *p)
{
	*get_tls_cl() += *p;
}
