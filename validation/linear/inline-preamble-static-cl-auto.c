struct __attribute__((packed)) sf {
	char c;
	int i;
};

int tu2_auto(void)
{
	return test_auto_nested_static() + test_autotype_nested_static();
}

int test_generic_auto_typeof_ptr(void)
{
	struct local_s {
		typeof(__builtin_choose_expr(
			__builtin_has_attribute(struct sf, packed),
			(long long)0, (short)0)) f;
	};
	int r = _Generic(1, int: ({
		auto x = (struct local_s){ .f = 7 };
		enum { N = sizeof(x) };
		struct local_s *p = &x;
		(void)N;
		p->f;
	}));
	return r;
}

/*
 * check-name: inline-preamble-static-cl-auto
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl -include ./linear/inline-preamble-static-cl-auto.inc ./linear/inline-preamble-static-cl-auto-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): load\.16[[:space:]]
 * check-output-pattern(2): add\.64 .*, \$2$
 * check-output-pattern(2): load\.64[[:space:]]
 * check-output-pattern(2): add\.64 .*, \$8$
 * check-output-contains: ret\.32 *\$7$
 */
