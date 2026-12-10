/*
 * A function declared with constexpr must also be reported if it is not
 * the first declarator of a declaration.
 */
constexpr int cx = 1, cf(void);

void f(void)
{
	constexpr int lcx = 1, lcf(void);
}

/*
 * check-name: c23-constexpr-comma
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-comma.c:5:23: error: function 'cf' cannot be declared constexpr
c23-constexpr-comma.c:9:32: error: function 'lcf' cannot be declared constexpr
 * check-error-end
 */
