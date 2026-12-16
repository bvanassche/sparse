static inline int h(void)
{
	switch (0) {
	case 1: ;
		static constexpr signed char x = 200;
	case 0:
		return x;
	}
	return 0;
}

int bad_caller(void)
{
	return h();
}

int clean_caller(void)
{
	int a = 1 / 0;
	int r = h();
	int b = 1 / 0;

	return a + r + b;
}

/*
 * check-name: bitwise-replay-no-leak-error
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
bitwise-replay-no-leak-error.c:5:50: error: constexpr initializer not representable in target type
bitwise-replay-no-leak-error.c:19:19: warning: division by zero
bitwise-replay-no-leak-error.c:21:19: warning: division by zero
 * check-error-end
 */
