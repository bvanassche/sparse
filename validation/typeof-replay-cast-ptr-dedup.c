/*
 * Replaying typeof((T (*)[N])0) must clear pending pointee warnings on the
 * cast-owned array target so later dereferencing the pointer does not emit
 * duplicate warnings.
 */
typedef unsigned int __attribute__((bitwise)) be32;

struct Flex {
	int n;
	int a[];
};

void f_s43(int n)
{
	typedef typeof((struct Flex (*)[2])0) t_flex;
	typedef typeof((int (*)[n])0) t_vla;
	typedef typeof((int (*)[((be32)0 == 1) + 1])0) t_bw;

	(void)__builtin_choose_expr(0, (int)sizeof(t_flex), 0);
	(void)__builtin_choose_expr(0, (int)sizeof(t_vla), 0);
	(void)__builtin_choose_expr(0, (int)sizeof(t_bw), 0);
	(void)sizeof(t_flex);
	(void)sizeof(t_vla);
	(void)sizeof(t_bw);
	(void)sizeof(*(t_flex)0);
	(void)sizeof(*(t_vla)0);
	(void)sizeof(*(t_bw)0);
}

/*
 * check-name: typeof-replay-cast-ptr-dedup
 * check-command: sparse -m64 -std=gnu23 -Wvla -Wbitwise -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
typeof-replay-cast-ptr-dedup.c:15:40: warning: array of flexible structures
typeof-replay-cast-ptr-dedup.c:16:33: warning: Variable length array is used.
typeof-replay-cast-ptr-dedup.c:17:35: warning: restricted be32 degrades to integer
 * check-error-end
 */
