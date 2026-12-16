struct flex {
	int n;
	int d[];
};

static inline void inl_flex(struct flex a[2])
{
	(void)a;
}

static inline void inl_vla(int n, int a[n])
{
	(void)a;
}

void caller(int n)
{
	if (0) {
		inl_flex((void *)0);
		inl_vla(n, (void *)0);
	}
	inl_flex((void *)0);
	inl_vla(n, (void *)0);
}

/*
 * check-name: decayed array parameter warning replay
 * check-command: sparse -Wflexible-array-array -Wvla -Wno-decl $file
 *
 * check-error-start
flex-array-decayed-param.c:6:42: warning: array of flexible structures
flex-array-decayed-param.c:11:41: warning: Variable length array is used.
 * check-error-end
 */
