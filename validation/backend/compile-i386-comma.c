/*
 * Verify that compile-i386 evaluates the left operand of a comma expression
 * for its side effects and returns the right operand instead of dying with
 * "unhandled binop ','". degenerate() also lowers make_s().arr[i] into a
 * comma expression that stores the call result into an anonymous temporary
 * without initializer; that temporary must be large enough for the whole
 * structure.
 */

int g;

int comma(int x, int y)
{
	return (x++, y);
}

int comma_global(int y)
{
	return (g = 5, y + g);
}

long long comma_ll(int x, long long y)
{
	return (x, y);
}

struct s {
	int arr[4];
};

extern struct s make_s(void);

int arr3(void)
{
	return make_s().arr[3];
}

/*
 * check-name: compile-i386-comma
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^comma:
 * check-output-contains: incl[[:space:]]*8(%esp)
 * check-output-contains: movl[[:space:]]*12(%esp), %eax[[:space:]]*# return
 * check-output-contains: movl[[:space:]]*\\$5, g
 * check-output-contains: movl[[:space:]]*12(%esp), %edx[[:space:]]*# return high
 * check-output-contains: movl[[:space:]]*%eax, 28(%esp)
 * check-output-contains: movl[[:space:]]*\\$12, %edx
 * check-output-excludes: FIXME
 * check-output-excludes: unhandled binop
 */
