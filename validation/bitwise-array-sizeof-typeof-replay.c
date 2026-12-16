/*
 * Replaying suppressed typeof() array warnings inside sizeof() must neither
 * cancel pending sizeof_vla_defer_list bitwise array-bound warnings nor
 * duplicate warnings for a directly handled VLA.
 */
typedef unsigned int __attribute__((bitwise)) be32;

extern int (*ep)[(__attribute__((force)) be32)4];

void test_const_bound(void)
{
	typedef typeof(*ep) A;

	if (0)
		(void)sizeof(A);
	(void)sizeof(A);
}

void test_struct_bound(void)
{
	struct {
		int a[(__attribute__((force)) be32)4];
	} *p = (void *)0;
	typedef typeof(*p) S;

	if (0)
		(void)sizeof(S);
	(void)sizeof(S);
}

void test_vla_no_dup(be32 n)
{
	typedef int (*P)[n];
	typedef typeof(*(P)0) A;

	if (0)
		(void)sizeof(A);
	(void)sizeof(A);
}

/*
 * check-name: bitwise-array-sizeof-typeof-replay
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-array-sizeof-typeof-replay.c:8:19: warning: restricted be32 degrades to integer
bitwise-array-sizeof-typeof-replay.c:22:24: warning: restricted be32 degrades to integer
bitwise-array-sizeof-typeof-replay.c:38:15: warning: cast from restricted be32
 * check-error-end
 */
