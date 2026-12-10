/*
 * The leaves of the initializer of an array of structures or unions are
 * the members of the elements. Emit them with their own type and size,
 * whether the initializer elides the braces of the elements, braces them or
 * initializes a designated range of elements, instead of emitting zeroes.
 */
struct s {
	int a, b;
};

struct m {
	char c;
	short h;
	int *p;
	long long q;
	char n[3];
};

union u {
	int i;
	char c;
};

int x;

struct s sa[2] = { 101, 102, 103, 104 };
struct s sb[2] = { { 111, 112 }, { 113, 114 } };
struct m sm[2] = {
	{ 'a', -121, &x, 0x123456789LL, "hi" },
	[1].h = 122, [1].p = &x + 1,
};
struct m sr[2] = { [0 ... 1] = { 31, 132, (void *)0, 133, "z" } };
union u ua[2] = { { 141 }, { .c = 42 } };
int nr[2][2] = { [0 ... 1] = { 151, 152 } };

/*
 * check-name: compile-i386-struct-array-init
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: zero[[:space:]]*16$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*101$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*102$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*103$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*104$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*111$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*112$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*113$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*114$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*97$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*-121$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*x$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*4886718345$
 * check-output-pattern(1): ^[[:space:]]*\\.string[[:space:]]*"hi"$
 * check-output-pattern(2): ^[[:space:]]*\\.zero[[:space:]]*3$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*122$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*x[+]4$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*12$
 * check-output-pattern(2): ^[[:space:]]*\\.byte[[:space:]]*31$
 * check-output-pattern(2): ^[[:space:]]*\\.value[[:space:]]*132$
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*133$
 * check-output-pattern(2): ^[[:space:]]*\\.string[[:space:]]*"z"$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*141$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*42$
 * check-output-pattern(2): ^[[:space:]]*\\.long[[:space:]]*151$
 * check-output-pattern(2): ^[[:space:]]*\\.long[[:space:]]*152$
 *
 * check-error-start
backend/compile-i386-struct-array-init.c:26:20: warning: missing braces around initializer
backend/compile-i386-struct-array-init.c:26:30: warning: missing braces around initializer
 * check-error-end
 */
