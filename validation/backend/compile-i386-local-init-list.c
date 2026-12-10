/*
 * Initialize automatic objects with an initializer list by zeroing their
 * stack slot and by storing each value at its offset instead of printing
 * "insert vN at [o:b] of x" lines that are not valid assembly.
 */
struct s {
	int a, b;
};

struct bf {
	unsigned int x:3, y:5;
	int z;
};

struct n {
	struct s in;
	char str[6];
	short h;
};

union u {
	int i;
	char c;
};

int f(int x)
{
	struct s v = { x, 2001 };

	return v.a + v.b;
}

int g(int x)
{
	int a[4] = { x, 2002, [3] = 2003 };

	return a[0] + a[1] + a[2] + a[3];
}

int h(int x)
{
	struct bf b = { x, 7, 2004 };

	return b.x + b.y + b.z;
}

int k(int x)
{
	struct n n = { { x, 2005 }, "hi", 2006 };

	return n.in.b + n.str[1] + n.h;
}

int m(int x)
{
	union u q = { .i = x, .c = 107 };

	return q.i;
}

/*
 * check-name: compile-i386-local-init-list
 * check-command: compile --arch=i386 -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-excludes: insert v
 * check-output-excludes: unexpected initializer list
 * check-output-pattern(1): movl[[:space:]]*\\$2001, [0-9]*[(]%esp[)]
 * check-output-pattern(1): movl[[:space:]]*\\$2002, [0-9]*[(]%esp[)]
 * check-output-pattern(1): movl[[:space:]]*\\$2003, [0-9]*[(]%esp[)]
 * check-output-pattern(1): movl[[:space:]]*\\$2004, [0-9]*[(]%esp[)]
 * check-output-pattern(1): movl[[:space:]]*\\$2005, [0-9]*[(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$104, [0-9]*[(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$105, [0-9]*[(]%esp[)]
 * check-output-pattern(1): movw[[:space:]]*\\$2006, [0-9]*[(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$107, [(]%esp[)]
 */
