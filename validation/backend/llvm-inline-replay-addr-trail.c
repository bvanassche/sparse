/*
 * Replaying preamble static inline wrappers across TUs must re-uninline
 * address-taking wrappers (get_w2 -> &wrap2 -> helper), handle trailing
 * redeclarations (static inline int wrap(int x);), and re-emit wrappers
 * calling non-inline TU-defined static helpers.
 */
static inline int helper(int x)
{
	return x + 100;
}
static int ni_helper(int x)
{
	return x + 100;
}

int (*(*f2_w2(void))(void))(int)
{
	return &get_w2;
}
int (*f2_w(void))(int)
{
	return &wrap;
}
int (*f2_ni(void))(int)
{
	return &wrap_ni;
}
int c2(int x)
{
	return wrap(x);
}

/*
 * check-name: llvm-inline-replay-addr-trail
 * check-command: sparse-llvm-dis -std=c11 -Wno-decl -include backend/llvm-inline-replay-addr-trail.inc backend/llvm-inline-replay-addr-trail-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): define internal \\(.*\\*\\|ptr\\) @get_w2
 * check-output-contains: ret \\(.*\\*\\|ptr\\) @wrap2\\.[0-9][0-9]*
 * check-output-pattern(2): define internal i32 @wrap2
 * check-output-contains: define internal i32 @wrap(i32
 * check-output-contains: define internal i32 @wrap\\.[0-9][0-9]*(i32
 * check-output-pattern(2): define internal i32 @wrap_ni
 * check-output-contains: add i32 .*, 100$
 * check-output-excludes: ^declare.*@wrap
 */
