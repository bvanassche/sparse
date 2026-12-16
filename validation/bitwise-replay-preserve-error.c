#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

typedef typeof((be32)0 == 1) td_err_preserve_t;

static void dead_first(void)
{
	if (0)
		(void)sizeof(td_err_preserve_t);
}

static void err_fn(int c)
{
	if (c)
		__context__(1);
	(void)undef_sym;
	{
		td_err_preserve_t v = 0;
		(void)v;
	}
	if (c)
		__context__(0);
}

static void clean_fn(void)
{
	td_err_preserve_t v = 0;

	(void)v;
}

/*
 * check-name: bitwise-replay-preserve-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wcontext -Wno-decl $file
 *
 * check-error-start
bitwise-replay-preserve-error.c:16:15: error: undefined identifier 'undef_sym'
bitwise-replay-preserve-error.c:4:17: warning: restricted be32 degrades to integer
bitwise-replay-preserve-error.c:21:9: warning: context imbalance in 'err_fn' - wrong count at exit
 * check-error-end
 */
