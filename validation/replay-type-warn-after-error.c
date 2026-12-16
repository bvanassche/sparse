#define __bitwise __attribute__((bitwise))
typedef int __bitwise bi_t;

struct Flex {
	int n;
	int a[];
};

struct Nested {
	struct Flex f;
	int x;
};

struct Bf {
	unsigned int b:3;
};

struct BfSign {
	typeof((int)0) s:3;
};

typedef int arr_bi_t[sizeof(bi_t) ? (bi_t)1 : (bi_t)2];
typedef struct Flex arr_flex_t[2];
typedef typeof(((struct Bf *)0)->b) bf_typeof_t;
typedef typeof((bi_t)0 == 1) raw_bi_t;

static void dead_first(void)
{
	if (0) {
		bf_typeof_t tb;
		raw_bi_t rb = 0;

		(void)sizeof(struct Nested);
		(void)sizeof(struct BfSign);
		(void)sizeof(arr_bi_t);
		(void)sizeof(arr_flex_t);
		(void)tb;
		(void)rb;
	}
}

void bad_fn(void)
{
	(void)undef_err;
	struct Nested ns;
	struct BfSign bs;
	arr_bi_t ba;
	arr_flex_t af;
	bf_typeof_t tb;
	raw_bi_t rb = 0;

	(void)ns;
	(void)bs;
	(void)ba;
	(void)af;
	(void)tb;
	(void)rb;
}

void clean_fn(void)
{
	struct Nested ns;
	struct BfSign bs;
	arr_bi_t ba;
	arr_flex_t af;
	bf_typeof_t tb;
	raw_bi_t rb = 0;

	(void)ns;
	(void)bs;
	(void)ba;
	(void)af;
	(void)tb;
	(void)rb;
}

/*
 * check-name: replay-type-warn-after-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wflexible-array-nested -Wflexible-array-array -Wdefault-bitfield-sign -Wno-decl $file
 *
 * check-error-start
replay-type-warn-after-error.c:44:15: error: undefined identifier 'undef_err'
replay-type-warn-after-error.c:10:21: warning: nested flexible array
replay-type-warn-after-error.c:19:27: warning: dubious bitfield without explicit `signed' or `unsigned'
replay-type-warn-after-error.c:22:48: warning: cast to restricted bi_t
replay-type-warn-after-error.c:22:38: warning: cast to restricted bi_t
replay-type-warn-after-error.c:22:38: warning: restricted bi_t degrades to integer
replay-type-warn-after-error.c:23:31: warning: array of flexible structures
replay-type-warn-after-error.c:15:23: warning: typeof applied to bitfield type
replay-type-warn-after-error.c:25:17: warning: restricted bi_t degrades to integer
 * check-error-end
 */
