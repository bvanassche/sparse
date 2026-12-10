/*
 * Emit the initialized elements of the flexible array member of a static
 * structure object (GNU extension) instead of dropping them, and include
 * them in the object size as 'gcc -m32' does: the size of the structure
 * plus the size of the initialized elements, even if the flexible array
 * member starts in the tail padding of the structure. Warn about the
 * initializer of the flexible array member of a nested structure, which
 * gcc rejects, instead of extending the object.
 */
struct fi {
	int n;
	int d[];
};

struct fc {
	int n;
	char c;
	char d[];
};

struct fs {
	short n;
	short d[];
};

struct fb {
	int n;
	struct {
		char a;
		int b:4;
	} d[];
};

struct fi gfi = { 201, { 202, 203 } };
struct fc gfc = { 204, 205, { 206 } };
struct fc gstr = { 207, 208, "hello" };
struct fs gfs = { 209, { [2] = 210 } };
struct fi gone = { 211, { 212 } };
struct fb gfb = { 213, { { 214, 3 }, { 215, -2 } } };
struct fi gnone = { 216 };

union uf {
	int a;
	struct fi s;
} guf = { .s = { 221, { 222 } } };

int f(void)
{
	static struct fi ls = { 217, { 218, 219, 220 } };

	return ls.d[2];
}

struct empty {
};

struct only_fam {
	char d[];
};

struct with_empty {
	struct empty e;
	int d[];
};

struct only_fam_int {
	int d[];
};

struct only_fam gof = { { 11, 12, 13 } };
struct only_fam gof_str = { "abc" };
struct with_empty gwe = { {}, { 223, 224 } };
struct only_fam_int gofi = { { 225, 226 } };

int f_fam(void)
{
	static struct only_fam lof = { { 21, 22, 23 } };

	return lof.d[2];
}

/*
 * check-name: compile-i386-flex-array-data
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: not implemented
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gfi, 12$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gfc, 9$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gstr, 14$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gfs, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gone, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gfb, 12$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gnone, 4$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*\\.L[0-9]*, 16$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*202$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*203$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*-50$
 * check-output-pattern(1): ^[[:space:]]*\\.string[[:space:]]*"hello"$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*210$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*212$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*-42$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*-41$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*14$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*218$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*219$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*220$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*guf, 4$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*221$
 * check-output-excludes: ^[[:space:]]*\\.long[[:space:]]*222$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gof, 3$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*11$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*12$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*13$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gof_str, 4$
 * check-output-pattern(1): ^[[:space:]]*\\.string[[:space:]]*"abc"$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gwe, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*223$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*224$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gofi, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*225$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*226$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*\\.L[0-9]*, 3$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*21$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*22$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*23$
 *
 * check-error-start
backend/compile-i386-flex-array-data.c:45:25: warning: nested flexible array member initializer not supported
 * check-error-end
 */
