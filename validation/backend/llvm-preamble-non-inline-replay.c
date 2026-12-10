void tu_hook(void);
void tu_hook_pub(void);

static inline int inline_callee(int x)
{
	if (x > 0)
		tu_hook();
	else
		tu_hook_pub();
	return x + 1;
}

int use_pre(int x)
{
	return pre_fn(x) + pre_fp(x) + pre_pub_fn(x);
}

/*
 * check-name: llvm-preamble-non-inline-replay
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-preamble-non-inline-replay.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^define internal i32 @inline_callee(
 * check-output-pattern(1): call void @tu_hook()
 * check-output-pattern(1): call void @tu_hook_pub()
 * check-output-pattern(1): ^define internal i32 @pre_fn(
 * check-output-pattern(1): ^define i32 @pre_pub_fn(
 */
