/*
 * Verify dead-if suppression interactions:
 * 1. !bos_uneval __builtin_object_size() does not leak blocked state into a
 *    sibling __builtin_object_size(..., 3) in a dead if condition.
 * 2. Dereferencing typeof(&compound_literal) and decayed array compound
 *    literals first examined in a dead if arm emits warnings once.
 * 3. Suppressed replay errors before a trailing type warning in typeof() do
 *    not wipe the trailing warning.
 * 4. A static compound literal with an error first seen in a dead if arm
 *    under __builtin_constant_p() does not duplicate errors on live use.
 */
typedef unsigned int __attribute__((bitwise)) be32;

struct Flex {
	int n;
	int a[];
};

int f_bos_dead(char *p, int n)
{
	char buf[16];
	char *q = buf;
	int r = 0;

	if ((__builtin_object_size(q + ({ 0; }), 0) - 16) +
	    __builtin_object_size(p + n, 3))
		r = (be32)1;
	return r;
}

typedef typeof(&(struct Flex[2]){ 0 }) T_ptr_cl;
typedef typeof(&(int[((be32)0 == 1) + 1]){ 0 }) T_ptr_arr;
typedef typeof((struct Flex[2][2]){ 0 } + 0) T_decay_cl;

int f_ptr_cl_dead(void)
{
	if (0)
		return (int)sizeof(T_ptr_cl) + (int)sizeof(T_ptr_arr) +
		       (int)sizeof(T_decay_cl);
	return 0;
}

int f_ptr_cl_live(void)
{
	return (int)sizeof(*(T_ptr_cl)0) + (int)sizeof(*(T_ptr_arr)0) +
	       (int)sizeof(*(T_decay_cl)0);
}

typedef typeof(*((void)(int){ 1 + (void)0 }, &(struct Flex[2]){ 0 })) T_flex;
typedef typeof(*((void)(int){ 1 + (void)0 }, (int (*)[((be32)0 == 1) + 1])0)) T_bw;

int f_inner_dead(void)
{
	if (0)
		return (int)sizeof(T_flex) + (int)sizeof(T_bw);
	return 0;
}

int f_inner_live(void)
{
	return (int)sizeof(T_flex) + (int)sizeof(T_bw);
}

int f_inner_live2(void)
{
	return (int)sizeof(T_flex) + (int)sizeof(T_bw);
}

static inline int cl_err_helper(void)
{
	return (static const int){ 1 + (void)0 };
}

int f_cl_err_dead(void)
{
	if (0)
		return __builtin_constant_p(cl_err_helper());
	return 0;
}

int f_cl_err_live(void)
{
	return cl_err_helper();
}

/*
 * check-name: dead-if-bos-typeof-cl-dedup
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
dead-if-bos-typeof-cl-dedup.c:31:29: warning: array of flexible structures
dead-if-bos-typeof-cl-dedup.c:32:24: warning: restricted be32 degrades to integer
dead-if-bos-typeof-cl-dedup.c:33:31: warning: array of flexible structures
dead-if-bos-typeof-cl-dedup.c:49:33: error: incompatible types for operation (+):
dead-if-bos-typeof-cl-dedup.c:49:33: error: non-constant initializer for static object
dead-if-bos-typeof-cl-dedup.c:50:33: error: incompatible types for operation (+):
dead-if-bos-typeof-cl-dedup.c:50:33: error: non-constant initializer for static object
dead-if-bos-typeof-cl-dedup.c:49:59: warning: array of flexible structures
dead-if-bos-typeof-cl-dedup.c:50:57: warning: restricted be32 degrades to integer
dead-if-bos-typeof-cl-dedup.c:71:38: error: incompatible types for operation (+):
dead-if-bos-typeof-cl-dedup.c:71:38: error: non-constant initializer for static object
 * check-error-end
 */
