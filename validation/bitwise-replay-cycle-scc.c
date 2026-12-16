#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;
static constexpr be32 CE = (__force be32)4;

struct scc_b;
struct scc_a {
	struct scc_b *b;
	typeof(sizeof(struct scc_b)) x;
};
struct scc_b {
	struct scc_a *a;
	int arr[CE];
};

static void scc_dead(void)
{
	if (0)
		(void)sizeof(struct scc_a);
}

static void scc_err(void)
{
	(void)undef_scc;
	{
		struct scc_b vb;
		(void)vb;
	}
}

static void scc_ok(void)
{
	struct scc_a va;

	(void)va;
}

/*
 * check-name: bitwise-replay-cycle-scc
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-replay-cycle-scc.c:24:15: error: undefined identifier 'undef_scc'
bitwise-replay-cycle-scc.c:13:17: warning: restricted be32 degrades to integer
 * check-error-end
 */
