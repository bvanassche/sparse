struct __attribute__((packed)) sf {
	int x;
};

int tu2_direct(void)
{
	td_sz_t v = 0;

	return sizeof(v);
}

int tu2_f(void)
{
	return f_td() + f_td_auto();
}

/*
 * check-name: inline-preamble-typedef-typeof-body
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl -include linear/inline-preamble-typedef-typeof-body.inc linear/inline-preamble-typedef-typeof-body-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ret\\.32.*\\$4$
 * check-output-pattern(1): ret\\.32.*\\$8$
 * check-output-pattern(1): ret\\.32.*\\$16$
 */
