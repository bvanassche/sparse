/*
 * Function-local static structure and union objects have static storage
 * duration. Emit them as static data like local static arrays instead of
 * initializing them on the stack on every call.
 */
struct s {
	int a, b;
};

union u {
	int i;
	short h;
};

int g;

int f(void)
{
	static struct s x = { 201, 202 };

	return x.a++;
}

int f2(void)
{
	static struct s y;

	return y.b++;
}

int *f3(void)
{
	static struct {
		int *p;
		int v;
	} z = { &g, 203 };

	return z.p;
}

int f4(void)
{
	static union u w = { .h = 204 };

	return w.i++;
}

/*
 * check-name: compile-i386-local-static-struct
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: insert v
 * check-output-excludes: \\$20[1-4]
 * check-output-pattern(3): ^[[:space:]]*\\.data$
 * check-output-pattern(2): ^[[:space:]]*\\.size[[:space:]]*\\.L[0-9]*, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*\\.L[0-9]*, 4$
 * check-output-pattern(3): ^[[:space:]]*\\.type[[:space:]]*\\.L[0-9]*, @object$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*201$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*202$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*g$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*203$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*204$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*2$
 * check-output-pattern(1): ^[[:space:]]*\\.local[[:space:]]*\\.L[0-9]*$
 * check-output-pattern(1): ^[[:space:]]*\\.comm[[:space:]]*\\.L[0-9]*,8,4$
 * check-output-pattern(4): movl[[:space:]]*\\$\\.L[0-9]*, %eax
 */
