#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct flex {
	int n;
	long data[];
};

struct dead_nested_flex {
	struct flex f;
};

static unsigned long helper(int c, int x)
{
	if (0) {
		if (c)
			(void)((be32)1 + x);
		return sizeof(struct dead_nested_flex);
	}
	return 0;
}

static unsigned long live_wrap(int c, int x)
{
	unsigned long v = helper(c, x);
	struct dead_nested_flex d;
	(void)d;
	return v + (unsigned long)((__attribute__((force)) int)(be32)x);
}

/*
 * check-name: bitwise-replay-nested-suppress
 * check-command: sparse -Wbitwise -Wflexible-array-nested -Wsparse-error -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
bitwise-replay-nested-suppress.c:10:21: error: nested flexible array
bitwise-replay-nested-suppress.c:28:65: error: cast to restricted be32
 * check-error-end
 */
