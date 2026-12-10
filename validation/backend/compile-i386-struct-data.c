/*
 * Emit global and file-scope static structure and union objects as data
 * instead of printing a dump of the structure members, including designated
 * initializers, nested aggregates, address constants, compound literal
 * initializers and objects without an initializer. Warn instead of silently
 * dropping the initializer of a flexible array member.
 */
struct s {
	int a, b;
};

struct n {
	char c;
	struct s in;
	int *p;
	short t[3];
};

union u {
	int i;
	char c[8];
};

struct s g = { 101, 102 };
static struct s h = { .b = 103 };
struct s *ph = &h;
struct s z;
struct s z;
struct n gn = { 'x', { 105, 106 }, &g.b, { 107, 108 } };
union u gu = { .c = "ab" };
union u gu2 = { 109 };
int *pb = &h.b;
static struct s sz;
struct s *psz = &sz;
struct s gdes = { .b = 110, .a = 111 };
struct s gcl = (struct s){ 112, 113 };

struct flex {
	int n;
	int d[];
} gfl = { 114, { 115 } };

/*
 * check-name: compile-i386-struct-data
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: at offset
 * check-output-excludes: ^ {
 * check-output-pattern(10): ^\\.globl[[:space:]]
 * check-output-contains: ^\\.globl g$
 * check-output-excludes: ^\\.globl h$
 * check-output-pattern(1): ^\\.globl gn$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*g, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*h, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gu, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gu2, 8$
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*gn, 24$
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*gdes, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.type[[:space:]]*g, @object$
 * check-output-pattern(1): ^[[:space:]]*\\.type[[:space:]]*h, @object$
 * check-output-pattern(1): ^[[:space:]]*\\.type[[:space:]]*gn, @object$
 * check-output-pattern(1): ^[[:space:]]*\\.type[[:space:]]*gu, @object$
 * check-output-pattern(1): ^[[:space:]]*\\.type[[:space:]]*gu2, @object$
 * check-output-pattern(1): ^[[:space:]]*\\.type[[:space:]]*gdes, @object$
 * check-output-pattern(1): ^g:$
 * check-output-pattern(1): ^h:$
 * check-output-pattern(1): ^gn:$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*101$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*102$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*103$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*120$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*105$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*106$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*g[+]4$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*107$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*108$
 * check-output-pattern(1): ^[[:space:]]*\\.string[[:space:]]*"ab"$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*5$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*109$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*h$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*h[+]4$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*sz$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*111$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*110$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*112$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*113$
 * check-output-pattern(1): ^[[:space:]]*\\.size[[:space:]]*gfl, 4$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*114$
 * check-output-excludes: ^[[:space:]]*\\.long[[:space:]]*115$
 * check-output-pattern(1): ^[[:space:]]*\\.comm[[:space:]]*z,8,4$
 * check-output-pattern(1): ^[[:space:]]*\\.local[[:space:]]*sz$
 * check-output-pattern(1): ^[[:space:]]*\\.comm[[:space:]]*sz,8,4$
 *
 * check-error-start
backend/compile-i386-struct-data.c:41:18: warning: flexible array member initializer not implemented
 * check-error-end
 */
