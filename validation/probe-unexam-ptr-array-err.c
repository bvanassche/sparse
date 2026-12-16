/*
 * Readonly probes must not share unexamined SYM_ARRAY members of pointers,
 * otherwise suppressed probe examination swallows array-size/alignment errors
 * and corrupts sizeof().
 */
struct Bad;
typedef struct Bad * __attribute__((aligned(16))) p16;

struct S1 {
	p16 p[2];
	int ok;
};

struct S2 {
	struct Bad *p[0x3fffffffffffffffULL];
	int ok;
};

int probe_fn(int x)
{
	struct S1 *s1 = (void *)0;
	struct S2 *s2 = (void *)0;
	char buf[8];

	return __builtin_object_size((s1->ok && s2->ok && x) ? buf : buf + 1, 0);
}

struct S1 live_s1;
int live_sz2(void)
{
	return (int)sizeof(struct S2);
}

/*
 * check-name: probe-unexam-ptr-array-err
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-unexam-ptr-array-err.c:10:14: error: size of array element is not a multiple of its alignment
probe-unexam-ptr-array-err.c:15:22: error: array is too large
 * check-error-end
 */
