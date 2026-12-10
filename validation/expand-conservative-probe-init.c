/*
 * Conservative probes in constant_symbol_value() must clone unexpanded symbol
 * initializers with silent_override enabled instead of expanding the live AST
 * in place, so non-conservative warnings such as -Wcast-truncate still fire
 * during normal expansion of live objects while unevaluated probes stay quiet
 * on -Woverride-init and live objects emit -Woverride-init once.
 */
struct tr {
	int a;
	char c;
	int b;
};

constexpr struct tr g_ce = { .a = 0, .c = (char)0x1200, .b = 1 };
void *g_ptr = (void *)g_ce.a;

static const struct tr g_st = { .a = 0, .c = (char)0x1200, .b = 1 };
int f_st(void)
{
	return (int)sizeof(char[g_st.b]) + g_st.c;
}

struct ov {
	int a;
	int b;
};

static const struct ov g_ov = { .a = 0, .b = 1, .a = 0 };
int f_ov(void)
{
	return (int)sizeof(char[g_ov.b]) + g_ov.a;
}

int f_uneval_ov(void)
{
	return (int)sizeof(({
		constexpr struct ov x = { .a = 0, .b = 1, .a = 0 };
		char buf[x.b];
		buf[0];
	}));
}

/* An array dimension probe must not report the override a second time. */
int f_probe_ov(void)
{
	return (int)sizeof(char[({ struct ov o = { .a = 0, .b = 1, .a = 0 }; 1; })]);
}

/*
 * check-name: expand-conservative-probe-init
 * check-command: sparse -std=gnu23 -Woverride-init -Wcast-truncate -Wno-decl -Wno-vla $file
 *
 * check-error-start
expand-conservative-probe-init.c:14:49: warning: cast truncates bits from constant value (1200 becomes 0)
expand-conservative-probe-init.c:17:52: warning: cast truncates bits from constant value (1200 becomes 0)
expand-conservative-probe-init.c:28:34: warning: Initializer entry defined twice
expand-conservative-probe-init.c:28:50:   also defined here
expand-conservative-probe-init.c:46:53: warning: Initializer entry defined twice
expand-conservative-probe-init.c:46:69:   also defined here
 * check-error-end
 */
