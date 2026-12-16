#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

static void f(int x)
{
	struct S {
		int arr[(be32)0 + 1];
		typeof(1.0) __bitwise bad;
	};
	struct S *p = (void *)0;
	char buf[8];

	(void)__builtin_object_size((p->arr[0] && x) ? buf : buf + 1, 0);
}

static void g(int x)
{
	struct S2 {
		int v;
		typeof(1.0) __bitwise bad2;
	};
	struct S2 *q = (void *)0;
	char buf[8];

	(void)__builtin_object_size((q->v && x) ? buf : buf + 1, 0);
}

struct BadBf {
	int b : 65;
};

static int probe_bf_width(int x)
{
	struct BadBf *p = (void *)0;
	char buf[8];

	return (int)__builtin_object_size((p->b && x) ? buf : buf + 1, 0);
}
static struct BadBf live_bf;

struct FlexBad {
	int d[];
	int after;
};

static int probe_flex_bad(int x)
{
	struct FlexBad *p = (void *)0;
	char buf[8];

	return (int)__builtin_object_size((p->after && x) ? buf : buf + 1, 0);
}
static struct FlexBad live_flex;

/*
 * check-name: bitwise-probe-tag-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-probe-tag-error.c:7:26: warning: restricted be32 degrades to integer
bitwise-probe-tag-error.c:8:39: error: invalid modifier
bitwise-probe-tag-error.c:20:39: error: invalid modifier
bitwise-probe-tag-error.c:29:15: error: bitfield 'b' is wider (65) than its type (int)
bitwise-probe-tag-error.c:42:13: error: flexible array member 'd' is not last
 * check-error-end
 */
