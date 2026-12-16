#define __bitwise __attribute__((bitwise))
typedef unsigned char __bitwise be8;
typedef typeof(L'x') __bitwise bw_wchar;
struct s {
	be8 b[4];
};

static be8 a1[4] = "abc";
static be8 a2[4] = { "abc" };
static be8 a3[] = "abc";
static const be8 a4[4] = "abc";
static bw_wchar w1[4] = L"ab";
static struct s s1 = { .b = "abc" };

static char ok1[4] = "abc";
static const unsigned char ok2[] = "abc";
static typeof(L'x') ok3[4] = L"ab";

static be8 *test(void)
{
	(void)a1; (void)a2; (void)a3; (void)a4; (void)w1; (void)s1;
	(void)ok1; (void)ok2; (void)ok3;
	return (be8[4]){ "abc" };
}

/*
 * check-name: bitwise-string-init
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-string-init.c:8:20: error: invalid initializer
bitwise-string-init.c:9:22: warning: incorrect type in initializer (different base types)
bitwise-string-init.c:9:22:    expected restricted be8
bitwise-string-init.c:9:22:    got char *
bitwise-string-init.c:10:19: error: invalid initializer
bitwise-string-init.c:11:26: error: invalid initializer
bitwise-string-init.c:12:25: error: invalid initializer
bitwise-string-init.c:13:25: warning: missing braces around initializer
bitwise-string-init.c:13:29: warning: incorrect type in initializer (different base types)
bitwise-string-init.c:13:29:    expected restricted be8
bitwise-string-init.c:13:29:    got char *
bitwise-string-init.c:23:26: warning: incorrect type in initializer (different base types)
bitwise-string-init.c:23:26:    expected restricted be8
bitwise-string-init.c:23:26:    got char *
bitwise-string-init.c:23:26: warning: non size-preserving pointer to integer cast
 * check-error-end
 */
