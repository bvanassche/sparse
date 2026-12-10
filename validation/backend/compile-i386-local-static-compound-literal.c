/*
 * A compound literal that initializes a function-local static structure or
 * union object has automatic storage duration since it occurs in a
 * function body. Emit the values of its initializer list as the static
 * data of the object instead of warning and emitting zeroes.
 */
struct s {
	int a, b;
};

union u {
	int i;
	short h;
};

static struct s g = (struct s){ 3001, 3002 };

int *f(void)
{
	static struct s c = (struct s){ 3003, 3004 };

	return &c.a;
}

int *f2(void)
{
	static union u d = (union u){ .h = 3005 };

	return &d.i;
}

struct s *f3(void)
{
	return &g;
}

/*
 * check-name: compile-i386-local-static-compound-literal
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: unsupported
 * check-output-excludes: \\$300[1-5]
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*3001$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*3002$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*3003$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*3004$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*3005$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*2$
 */
