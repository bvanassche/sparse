/*
 * Verify replay_suppressed_type_warnings_rec() does not wipe un-emitted inner
 * warnings on typeof(expr) when a preceding suppressed replay error blocks
 * warnings during evaluate_expression(raw).
 */
typedef unsigned int __attribute__((bitwise)) be32;

struct Flex {
	int n;
	int a[];
};

typedef typeof(*((void)(int){ 1 + (void)0 }, &(struct Flex[2]){ 0 })) T_flex;
typedef typeof(*((void)(int){ 1 + (void)0 }, (int (*)[((be32)0 == 1) + 1])0)) T_bw;

int f0(void)
{
	(void)undef_s41;
	return (int)sizeof(T_flex) + (int)sizeof(T_bw);
}

int f1(void)
{
	return (int)sizeof(T_flex) + (int)sizeof(T_bw);
}

int f2(void)
{
	return (int)sizeof(T_flex) + (int)sizeof(T_bw);
}

/*
 * check-name: typeof-replay-posterr-inner-warn
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
typeof-replay-posterr-inner-warn.c:18:15: error: undefined identifier 'undef_s41'
typeof-replay-posterr-inner-warn.c:13:33: error: incompatible types for operation (+):
typeof-replay-posterr-inner-warn.c:13:33:    int
typeof-replay-posterr-inner-warn.c:13:33:    void
typeof-replay-posterr-inner-warn.c:13:33: error: non-constant initializer for static object
typeof-replay-posterr-inner-warn.c:14:33: error: incompatible types for operation (+):
typeof-replay-posterr-inner-warn.c:14:33:    int
typeof-replay-posterr-inner-warn.c:14:33:    void
typeof-replay-posterr-inner-warn.c:14:33: error: non-constant initializer for static object
typeof-replay-posterr-inner-warn.c:13:59: warning: array of flexible structures
typeof-replay-posterr-inner-warn.c:14:57: warning: restricted be32 degrades to integer
 * check-error-end
 */
