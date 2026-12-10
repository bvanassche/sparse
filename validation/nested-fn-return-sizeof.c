/*
 * Parsing a nested function must save and restore current_fn so subsequent
 * constructs in the enclosing function (sizeof(({ return 0; 1; })), __func__,
 * parse-time __builtin_va_start(), and label checks) continue to see the
 * enclosing function instead of crashing or emitting bogus errors.
 */
static int test_nested_then_sizeof_return(void)
{
	int nested(void)
	{
		return 0;
	}
	enum {
		E = sizeof(({
			return 0;
			1;
		}))
	};
	return nested() + E;
}

static const char *test_nested_then_func(void)
{
	int nested(void)
	{
		return 0;
	}
	(void)nested;
	return __func__;
}

static int test_nested_then_va_start(int x, ...)
{
	int nested(void)
	{
		return 0;
	}
	__builtin_va_list ap;
	enum {
		E = sizeof(__builtin_va_start(ap, x), 0)
	};
	return nested() + E;
}

static int outer_one(void)
{
	int x = ({
		int in(void)
		{
			return 1;
		}
		in();
	});
	_Static_assert(sizeof(__func__) == 10, "outer_one");
	return x;
}

static int outer_two_much_longer(void)
{
	_Static_assert(sizeof(__func__) == 22, "outer_two");
	return outer_one();
}

/*
 * check-name: nested-fn-return-sizeof
 */
