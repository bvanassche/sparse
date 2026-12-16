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

struct ArrFlexWrap {
	struct Flex a[2];
};

typedef typeof(((struct Bf *)0)->b) bf_typeof_t;
typedef typeof((bi_t)0 == 1) raw_bi_t;

void bad_fn(void)
{
	(void)undef_err;
	struct Nested ns;
	struct BfSign bs;
	struct ArrFlexWrap af;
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
	struct ArrFlexWrap af;
	bf_typeof_t tb;
	raw_bi_t rb = 0;

	(void)ns;
	(void)bs;
	(void)af;
	(void)tb;
	(void)rb;
}

/*
 * check-name: replay-type-warn-first-after-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wflexible-array-nested -Wflexible-array-array -Wdefault-bitfield-sign -Wno-decl $file
 *
 * check-error-start
replay-type-warn-first-after-error.c:31:15: error: undefined identifier 'undef_err'
replay-type-warn-first-after-error.c:10:21: warning: nested flexible array
replay-type-warn-first-after-error.c:19:27: warning: dubious bitfield without explicit `signed' or `unsigned'
replay-type-warn-first-after-error.c:23:22: warning: array of flexible structures
replay-type-warn-first-after-error.c:15:23: warning: typeof applied to bitfield type
replay-type-warn-first-after-error.c:27:17: warning: restricted bi_t degrades to integer
 * check-error-end
 */
