static inline void unused_pre_vla(int n)
{
	int a[n];
	extern int f_pre_vla(int (*p)[sizeof(a)]);
	extern int f_pre_vla(int (*p)[sizeof(a)]);
	(void)f_pre_vla;
}

static inline void unused_pre_param_vla(int n)
{
	extern int f_pre_param(int (*p)[n]);
	extern int f_pre_param(int (*p)[n]);
	(void)f_pre_param;
}
