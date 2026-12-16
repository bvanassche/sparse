#define __bitwise __attribute__((bitwise))
typedef int __bitwise bi_t;

bi_t gn;

struct S_bw {
	int a[(bi_t)1];
};

typedef int M_bw[2][(bi_t)1];
typedef int G_vla[2][gn];
typedef void (*FP_err)(typeof((bi_t)0 == 1) __bitwise);
typedef typeof((bi_t)0 == 1) __bitwise *P_err;
typedef typeof((bi_t)0 == 1) __bitwise *P_raw;

void dead_then_live(void)
{
	if (0) {
		P_raw pr = nullptr;
		(void)pr;
	}
	P_raw pr2 = nullptr;
	(void)pr2;
}

void bad_fn(void)
{
	(void)undef_err;
	struct S_bw s;
	FP_err fp = nullptr;
	P_err pe = nullptr;

	(void)s;
	(void)sizeof(M_bw);
	(void)sizeof(G_vla);
	(void)fp;
	(void)pe;
}

void clean_fn(void)
{
	struct S_bw s;
	FP_err fp = nullptr;
	P_err pe = nullptr;

	(void)s;
	(void)sizeof(M_bw);
	(void)sizeof(G_vla);
	(void)fp;
	(void)pe;
}

/*
 * check-name: bitwise-replay-ptr-typeof-dead
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-replay-ptr-typeof-dead.c:14:17: warning: restricted bi_t degrades to integer
bitwise-replay-ptr-typeof-dead.c:28:15: error: undefined identifier 'undef_err'
bitwise-replay-ptr-typeof-dead.c:7:16: warning: cast to restricted bi_t
bitwise-replay-ptr-typeof-dead.c:7:16: warning: restricted bi_t degrades to integer
bitwise-replay-ptr-typeof-dead.c:12:32: warning: restricted bi_t degrades to integer
bitwise-replay-ptr-typeof-dead.c:13:17: warning: restricted bi_t degrades to integer
bitwise-replay-ptr-typeof-dead.c:10:22: warning: cast to restricted bi_t
bitwise-replay-ptr-typeof-dead.c:10:22: warning: restricted bi_t degrades to integer
bitwise-replay-ptr-typeof-dead.c:11:22: warning: Variable length array is used.
bitwise-replay-ptr-typeof-dead.c:48:15: warning: cast from restricted bi_t
 * check-error-end
 */
