static int test_dag(int x)
{
	int v0 = x + 1;
	int v1 = v0 + v0;
	int v2 = v1 + v1;
	int v3 = v2 + v2;
	int v4 = v3 + v3;
	int v5 = v4 + v4;
	int v6 = v5 + v5;
	int v7 = v6 + v6;
	int v8 = v7 + v7;
	int v9 = v8 + v8;
	int v10 = v9 + v9;
	int v11 = v10 + v10;
	int v12 = v11 + v11;
	int v13 = v12 + v12;
	int v14 = v13 + v13;
	int v15 = v14 + v14;
	int v16 = v15 + v15;
	int v17 = v16 + v16;
	int v18 = v17 + v17;
	int v19 = v18 + v18;
	int v20 = v19 + v19;
	int v21 = v20 + v20;
	int v22 = v21 + v21;
	int v23 = v22 + v22;
	int v24 = v23 + v23;
	int v25 = v24 + v24;
	int v26 = v25 + v25;
	int v27 = v26 + v26;
	int v28 = v27 + v27;
	int v29 = v28 + v28;
	int v30 = v29 + v29;
	return v30;
}

static int test_conservative_then_nonconservative(void)
{
	constexpr int zero = 1 - 1;
	void *p = (void *)zero;
	int a = zero ? 1 : 2;
	return a + zero + (p != (void *)0);
}

static int test_self_ref(void)
{
	int s = s + (1 / 0);
	return s;
}

static int test_conservative_dag(void)
{
	constexpr int v0 = 0;
	constexpr int v1 = v0 + v0;
	constexpr int v2 = v1 + v1;
	constexpr int v3 = v2 + v2;
	constexpr int v4 = v3 + v3;
	constexpr int v5 = v4 + v4;
	constexpr int v6 = v5 + v5;
	constexpr int v7 = v6 + v6;
	constexpr int v8 = v7 + v7;
	constexpr int v9 = v8 + v8;
	constexpr int v10 = v9 + v9;
	constexpr int v11 = v10 + v10;
	constexpr int v12 = v11 + v11;
	constexpr int v13 = v12 + v12;
	constexpr int v14 = v13 + v13;
	constexpr int v15 = v14 + v14;
	constexpr int v16 = v15 + v15;
	constexpr int v17 = v16 + v16;
	constexpr int v18 = v17 + v17;
	constexpr int v19 = v18 + v18;
	constexpr int v20 = v19 + v19;
	constexpr int v21 = v20 + v20;
	constexpr int v22 = v21 + v21;
	constexpr int v23 = v22 + v22;
	constexpr int v24 = v23 + v23;
	constexpr int v25 = v24 + v24;
	constexpr int v26 = v25 + v25;
	constexpr int v27 = v26 + v26;
	constexpr int v28 = v27 + v27;
	constexpr int v29 = v28 + v28;
	constexpr int v30 = v29 + v29;
	void *p = (void *)v30;
	return (v30 ? 1 : 2) + (p != (void *)0);
}

static inline int inline_local_helper(int x)
{
	int v = x + 1;
	return v + v;
}

static int test_inline_local_copies(int a, int b)
{
	return inline_local_helper(a) + inline_local_helper(b);
}

static int test_premature_init_memo(void)
{
	const int a = (int)sizeof(char[a + 1]) + (1 / 0);
	const int b = (int)sizeof(char[(b, 1)]) + (1 / 0);
	return a + b;
}

/*
 * check-name: expand-init-dag
 * check-command: sparse -std=c23 $file
 *
 * check-error-start
expand-init-dag.c:101:42: warning: Variable length array is used.
expand-init-dag.c:102:42: warning: Variable length array is used.
expand-init-dag.c:47:24: warning: division by zero
expand-init-dag.c:101:53: warning: division by zero
expand-init-dag.c:102:54: warning: division by zero
 * check-error-end
 */
