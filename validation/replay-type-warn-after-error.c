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
	arr_flex_t af;
	bf_typeof_t tb;
	raw_bi_t rb = 0;

	(void)ns;
	(void)bs;
	(void)af;
	(void)tb;
	(void)rb;
}

void clean_fn(void)
{
	struct Nested ns;
	struct BfSign bs;
	arr_flex_t af;
	bf_typeof_t tb;
	raw_bi_t rb = 0;

	(void)ns;
	(void)bs;
	(void)af;
	(void)tb;
	(void)rb;
}

/*
 * check-name: replay-type-warn-after-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wflexible-array-nested -Wflexible-array-array -Wdefault-bitfield-sign -Wno-decl $file
 *
 * check-error-start
replay-type-warn-after-error.c:42:15: error: undefined identifier 'undef_err'
replay-type-warn-after-error.c:10:21: warning: nested flexible array
replay-type-warn-after-error.c:19:27: warning: dubious bitfield without explicit `signed' or `unsigned'
replay-type-warn-after-error.c:22:31: warning: array of flexible structures
replay-type-warn-after-error.c:15:23: warning: typeof applied to bitfield type
replay-type-warn-after-error.c:24:17: warning: restricted bi_t degrades to integer
 * check-error-end
 */
