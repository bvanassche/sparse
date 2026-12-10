static int test_ok(int a, int b)
{
	int nested_ok(int i)
	{
		return i * 2;
	}
	return nested_ok(b);
}

static int test_ko(int a, int b)
{
	int nested_ko(int i)
	{
		return i * 2 + a;
	}
	return nested_ko(b);
}

static int test_inline(int a, int b)
{
	inline int nested(int i)
	{
		return i * 2;
	}
	return nested(b);
}

static int test_inline_ko(int a, int b)
{
	inline int nested(int i)
	{
		return i * 2 + a;
	}
	return nested(b);
}

/*
 * Nested functions have no linkage and must not conflict with file-scope
 * declarations of the same name (declared either before or after the block).
 */
extern long nested_fn_before(void);
extern long nested_auto_before(void);

static int test_nested_no_linkage(void)
{
	auto int nested_auto(void), nested_auto_second(void);
	auto int nested_auto_before(void);
	auto int nested_local = 0, nested_auto_mixed(void);
	int nested_fn_before(void)
	{
		return 6;
	}
	int nested_auto_before(void)
	{
		return 7;
	}
	int nested_fn(void)
	{
		return 1;
	}
	inline int nested_inl(void)
	{
		return 2;
	}
	int nested_auto(void)
	{
		return 3;
	}
	int nested_auto_second(void)
	{
		return 4;
	}
	int nested_auto_mixed(void)
	{
		return 5 + nested_local;
	}
	return nested_fn_before() + nested_auto_before() +
	       nested_fn() + nested_inl() + nested_auto() +
	       nested_auto_second() + nested_auto_mixed();
}

static long test_nested_no_linkage_2(void)
{
	auto long nested_auto(void), nested_auto_second(void);
	long nested_auto(void)
	{
		return 1;
	}
	long nested_auto_second(void)
	{
		return 2;
	}
	return nested_auto() + nested_auto_second();
}

long nested_fn(void);
long nested_fn(void)
{
	return 1;
}

extern long nested_inl;
extern long nested_auto(void);
extern long nested_auto_second(void);
extern long nested_auto_mixed(void);

/*
 * Non-capturing nested functions inside static inline functions must not
 * trigger 'unreplaced symbol' warnings when inlined, uninlined, or
 * redeclared.
 */
static inline int inl_nested_called(int x)
{
	int helper(int y) { return y + 1; }
	return helper(x);
}

static inline int inl_nested_redecl(int x)
{
	int helper(int y) { return y + 2; }
	return helper(x);
}
static inline int inl_nested_redecl(int x);

static inline int inl_nested_auto_fwd(int x)
{
	auto int helper(int y);
	int r = helper(x);
	int helper(int y) { return y + 3; }
	return r;
}

static inline int inl_nested_addr(int x)
{
	int helper(int y) { return y + 4; }
	return helper(x);
}

static int (*inl_nested_fp)(int) = inl_nested_addr;

static int test_inl_nested(int x)
{
	return inl_nested_called(x) + inl_nested_auto_fwd(x) + inl_nested_fp(x);
}

/*
 * check-name: nested-functions
 *
 * check-error-start
nested-functions.c:32:32: warning: unreplaced symbol 'a'
 * check-error-end
 */
