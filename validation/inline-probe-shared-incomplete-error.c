struct undef;

static inline int f1(void)
{
	static struct undef x = { 0 };

	return 1;
}

static inline int f2(void)
{
	static struct undef x = { 0 };

	return 1;
}

static inline int f3(void)
{
	static struct undef x = { 0 };

	return 1;
}

int test_switch_probe(void)
{
	switch (f1()) {
	case 1:
		return 1;
	}
	return 0;
}

int test_switch_followup(void)
{
	return f1();
}

unsigned long test_bos_arg1_probe(void)
{
	char buf[8];

	return __builtin_object_size(buf, f2());
}

int test_dead_bcp_vla_and_live(void)
{
	if (0) {
		int a[__builtin_constant_p(f3()) + 1];

		(void)a;
	}
	return f3();
}

/*
 * check-name: inline-probe-shared-incomplete-error
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
inline-probe-shared-incomplete-error.c:19:33: error: initializer for incomplete type
inline-probe-shared-incomplete-error.c:5:33: error: initializer for incomplete type
inline-probe-shared-incomplete-error.c:12:33: error: initializer for incomplete type
 * check-error-end
 */
