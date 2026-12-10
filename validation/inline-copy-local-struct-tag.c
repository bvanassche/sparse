/*
 * Duplicating function-scope local struct and union tags during inlining must
 * give each call site its own tag instance rather than sharing and mutating
 * the template tag across distinct calls.
 */
static inline int box_sz(int n)
{
	struct local_box {
		char a[n];
	};
	return sizeof(struct local_box);
}

int f1(void)
{
	return box_sz(4);
}

int f2(void)
{
	return box_sz(12);
}

static inline int u_sz(int n)
{
	union local_u {
		char a[n];
		int x;
	};
	return sizeof(union local_u);
}

int g1(void)
{
	return u_sz(4);
}

int g2(void)
{
	return u_sz(16);
}

/*
 * check-name: inline-copy-local-struct-tag
 * check-command: test-linearize -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32[[:space:]]*\\$4
 * check-output-contains: ret\\.32[[:space:]]*\\$12
 * check-output-contains: ret\\.32[[:space:]]*\\$16
 */
