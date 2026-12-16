#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct flex {
	int n;
	long data[];
};

struct nf {
	struct flex f;
};

struct Bad {
	int z;
};

static unsigned long probe_nested_replay(struct Bad *p)
{
	typedef typeof(int [__builtin_constant_p(sizeof(struct nf)) ? 1 : 1]) a_t;
	typedef typeof(int [sizeof(typeof(int [p->missing]))]) b_t;
	a_t *a = (void *)0;
	b_t *b = (void *)0;
	struct nf live;

	(void)live;
	return sizeof(*a) + sizeof(*b);
}

static unsigned long live_bitwise_after(int x)
{
	return (unsigned long)((__attribute__((force)) int)(be32)x);
}

/*
 * check-name: bitwise-replay-probe-suppress
 * check-command: sparse -Wbitwise -Wflexible-array-nested -Wsparse-error -Wno-vla -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
bitwise-replay-probe-suppress.c:20:49: error: no member 'missing' in struct Bad
bitwise-replay-probe-suppress.c:20:49: error: bad constant expression type
bitwise-replay-probe-suppress.c:20:49: error: no member 'missing' in struct Bad
bitwise-replay-probe-suppress.c:20:49: error: bad constant expression type
bitwise-replay-probe-suppress.c:20:29: error: cannot size expression
bitwise-replay-probe-suppress.c:10:21: error: nested flexible array
bitwise-replay-probe-suppress.c:31:61: error: cast to restricted be32
 * check-error-end
 */
